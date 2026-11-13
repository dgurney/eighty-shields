// What a unit finds on a tile it enters and what it takes off one
// (civ3/include/civ3/game/unit.h, civ3/include/civ3/game/player.h): a goody
// hut and its outcome, a barbarian camp, a flag's unit back at its capital,
// the units a battle's winner captures or destroys, and a pillage or bombard.
//
// The original reads the players' fields through the player's address
// where it has one and through the players_ globals where it indexes them
// by a player; the hand-written code does the same, as the tester keeps the
// two apart. neighbor_offset's offsets and the hut's flag of its outcome
// stay where the original's frame has them, and the calls are below them.

#include "civ3/game/animation_queue.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/sight.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

CIV3_RECOMPILED(main_screen_tile_on_screen);
CIV3_RECOMPILED(main_screen_redraw_explored_tile);
CIV3_RECOMPILED(main_screen_draw_tile);
CIV3_HAND_WRITTEN(main_screen_map_message);
CIV3_HAND_WRITTEN(main_screen_hut_message);
CIV3_RECOMPILED(advisor_close);
CIV3_RECOMPILED(play_sound_effect);
CIV3_HAND_WRITTEN(find_nearest_city);
CIV3_HAND_WRITTEN(map_resource_count);
CIV3_HAND_WRITTEN(map_set_resource_count);
CIV3_HAND_WRITTEN(count_bits);
CIV3_RECOMPILED(game_city_site_value);
CIV3_HAND_WRITTEN(player_spawn_unit);
CIV3_RECOMPILED(player_can_build_unit);
CIV3_HAND_WRITTEN(player_count_aggression);
CIV3_HAND_WRITTEN(player_civ_noun);
CIV3_HAND_WRITTEN(player_civ_adjective);
CIV3_RECOMPILED(city_add_population);
CIV3_RECOMPILED(mp_send_city);
CIV3_RECOMPILED(mp_send_city_owner);
CIV3_RECOMPILED(mp_send_city_name);
CIV3_RECOMPILED(mp_unlock_technology);
CIV3_RECOMPILED(unit_bombard_animation);
CIV3_RECOMPILED(text_param_string);
CIV3_HAND_WRITTEN(race_player);
CIV3_RECOMPILED(replay_add);
CIV3_HAND_WRITTEN(map_direction);
CIV3_RECOMPILED(animator_play_unit);
CIV3_RECOMPILED(animation_info_has);
CIV3_HAND_WRITTEN(game_preferences_for);
CIV3_HAND_WRITTEN(player_can_build_unit);
CIV3_HAND_WRITTEN(unit_despawn);
CIV3_RECOMPILED(main_screen_show_tile);
CIV3_RECOMPILED(mp_send_capture);
CIV3_RECOMPILED(mp_send_pillage);
CIV3_HAND_WRITTEN(map_territory_near);
CIV3_RECOMPILED(main_screen_watches_unit_at);
CIV3_RECOMPILED(unit_animate_strike);
CIV3_RECOMPILED(unit_play_attack_animation);
CIV3_HAND_WRITTEN(is_multiplayer_host);
CIV3_HAND_WRITTEN(player_spawn_at_capital);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(airfield_remove);
CIV3_HAND_WRITTEN(map_remove_outpost);
CIV3_HAND_WRITTEN(map_remove_radar_tower);
CIV3_HAND_WRITTEN(player_hut_kind);
CIV3_HAND_WRITTEN(player_hut_outcome);

namespace {

using civ3::City;
using civ3::Field;
using civ3::Game;
using civ3::IdList;
using civ3::Map;
using civ3::MapBuilding;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
using civ3::gaddr;
using civ3::biq::Civilization;
using civ3::biq::Tech;
using civ3::biq::UnitType;
using civ3::units::Stack;
using rc::Cpu;

constexpr uint32_t none = 0xFFFFFFFFu;
constexpr uint32_t player_size = sizeof(Player::Layout);
// The hut's outcomes (player_hut_kind's kinds): gold, a map of the land
// around, a city, nothing, the settler of start_unit_1, a unit, a tech,
// barbarians.
enum Outcome : int32_t { gold = 0, map_around = 1, city = 2, nothing = 3, settler = 4, unit = 5, tech = 6,
                         barbarians = 7 };
// The game's flag that keeps huts from giving cities [guess: its name].
constexpr uint32_t no_hut_cities = 0x400;
// The flags of the scenario's flag games (capture the flag, return it).
constexpr uint32_t flag_games = 0x24000;
// The civilizations' trait the hut asks of [guess: expansionist], by its
// has_trait (vtable slot 0).
constexpr uint32_t trait_2 = 2;
// The hut's draws: of the kind, by 20, the tribe, by 15 of a culture group,
// a tech's chance, by 100, the land's tiles revealed and a city's people
// added, by 4.
constexpr uint32_t kind_draw = 20, tribes_per_group = 15, tech_draw = 100, map_draw = 4, people_draw = 4;
// The tribe of none, and the game's bytes of the tribes in use (Game+0x70).
constexpr int32_t no_tribe = 0x4b;
constexpr uint32_t tribes_used = 0x70;
// The gold of a hut before and from the 50th turn, and a camp's.
constexpr int32_t early_gold = 25, late_gold = 50, late_turn = 50, camp_gold = 25;
// The sounds of a hut's gold and of the rest (play_sound_effect).
constexpr uint32_t sound_gold = 6, sound_hut = 3;
// The tiles a map reveals: neighbor_offset's 1 to 0x4c; the terrain of the
// coast it reveals off the landmass too.
constexpr int32_t map_tiles = 0x4d, coast = 0xb;
// The cities' least turn for a hut's city to grow, and the least distance
// in moves of the nearest city for a city, of barbarians.
constexpr int32_t city_unknown_least = 4, barbarian_city_distance = 2;
// The barbarians' units a hut may spawn, and their directions.
constexpr int32_t barbarian_units = 4;
// The ability of a unit that keeps barbarians in its hut [guess: what it is].
constexpr int32_t no_barbarians = 4;
// The hut's techs: the eras it gives, the depth of their prerequisites.
constexpr int32_t most_tech_era = 1, most_depth = 4, least_depth = -9999;
// A player's research slot of its AI's liking of a tech (vtable slot 0x54).
constexpr uint32_t tech_liking = 0x54;
// The tile's overlays (Tile::overlays): a goody hut, a camp, what a
// pillage takes and what it takes of the rest, a barricade, a fortress,
// craters; the river's bits (land improvements).
constexpr uint32_t hut_bit = 0x20, camp_bit = 0x80, pillaged = 0xf000001f, pillageable = 0x1000001f, land_improvements = 0xf,
                   barricade_bit = 0x10000000, fortress_bit = 0x10, railroad_bit = 2, craters_bit = 0x100;
// The abilities a capture asks of the units on the tile: a flag's, two
// that keep the unit from being captured or from its death being shown
// [guess: what 0x10 is], the army's, a great leader's and a tactical
// missile's.
constexpr int32_t flag_ability = 0xd, leader_ability_10 = 0x10, great_leader = 0x13, tactical_missile = 0x17;
constexpr int32_t army = UnitType::army;
// The game's flags of the flag games (Game::flags): capture the flag,
// return it.
constexpr uint32_t capture_the_flag = 0x4000, return_the_flag = 0x20000;
// The animations of a capture and of a death (Animation::Kind), and the
// game's preference bit of watching them.
constexpr uint32_t kind_captured = 10, kind_death = 6, watch_captures = 0x400;
// The replay's kind of a flag's return.
constexpr uint32_t replay_flag = 10;
// The ability a unit that has attacked needs to pillage (blitz).
constexpr int32_t blitz = 2;
constexpr uint32_t has_attacked = 4;
// The air class, whose bombards are bombings.
constexpr int32_t air = 2;
// The kinds of aggression a pillage counts against a tile's owner.
constexpr uint32_t aggression_pillage = 1;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

Player player_of(const Cpu& c, int32_t p) { return civ3::player(c, u32(p)); }
template <class T> Field<T> of_player(const Cpu& c, uint32_t first, int32_t p) {
	return {c.mem, first + u32(p) * player_size};
}
int32_t screen_player(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::screen_player); }
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::call_at(c, depth, civ3_is_multiplayer)) != 0; }
UnitType type_of(const Cpu& c, int32_t t) { return civ3::Ptr<UnitType>(c.mem, civ3::globals::scenario_unit_types)[u32(t)]; }
Tech tech_of(const Cpu& c, int32_t t) { return civ3::Ptr<Tech>(c.mem, civ3::globals::scenario_techs)[u32(t)]; }
Civilization civ_of(const Cpu& c, int32_t race) {
	return civ3::Ptr<Civilization>(c.mem, civ3::globals::scenario_civilizations)[u32(race)];
}

Unit unit_by_id(const Cpu& c, int32_t id) { return civ3::find_unit(civ3::the_unit_list(c), id); }
bool in_bounds(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	return civ3::direct_at<civ3::map::in_bounds>(c, depth, civ3::the_map(c), x, y);
}
bool type_has(Cpu& c, uint32_t depth, int32_t type, int32_t ability) {
	return civ3::direct_at<civ3::biq::unit_type::has_ability>(c, depth, type_of(c, type), ability);
}
// What the original inlines of has_ability: the unit's type's ability, or
// that of its army's units.
bool type_or_army_has(Cpu& c, uint32_t depth, const Unit& u, int32_t ability) {
	const int32_t of_army = civ3::direct_at<civ3::units::army_type>(c, depth, u);
	if (type_has(c, depth, u.type(), ability)) return true;
	return of_army != -1 && type_has(c, depth, of_army, ability);
}

// The tile's index, as the original inlines tile_at's: unchecked.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, tile_index(map, x, y));
}
bool on_map(const Map& m, int32_t x, int32_t y) { return x >= 0 && x < m.width() && y >= 0 && y < m.height(); }
uint32_t tile_call(Cpu& c, uint32_t depth, const Tile& t, uint32_t slot, std::initializer_list<uint32_t> args = {}) {
	return civ3::virtual_at(c, depth, t.addr, slot, args);
}

void text_param(Cpu& c, uint32_t depth, uint32_t index, uint32_t text) {
	civ3::call_at(c, depth, civ3_text_param_string, {index, text, none, none});
}
void sound(Cpu& c, uint32_t depth, const Player& p, uint32_t effect) {
	if (screen_player(c) == p.id()) civ3::call_at(c, depth, civ3_play_sound_effect, {effect});
}
bool on_screen(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	return static_cast<uint8_t>(civ3::method_at(c, depth, civ3_main_screen_tile_on_screen, civ3::globals::main_screen,
	                                            {u32(x), u32(y), 0, 0})) != 0;
}
// Whether the screen player has explored the tile at (x, y) by its index.
bool screen_explored(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const int32_t id = of_player<int32_t>(c, civ3::globals::players_id, screen_player(c));
	return (tile_there(c, depth, x, y).explored() & bit(id)) != 0;
}
// Whether the screen player sees (x, y): the first of the tile's bits by
// its index, the others by tile_at.
bool screen_sees(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const int32_t id = of_player<int32_t>(c, civ3::globals::players_id, screen_player(c));
	const uint32_t first = tile_there(c, depth, x, y).visible()[0];
	const Tile t = civ3::direct_at<civ3::map::tile_at>(c, depth, x, y);
	return ((first | t.visible()[1] | t.visible()[2] | t.visible_by_recon()) & bit(id)) != 0;
}

void set_gold(Cpu& c, uint32_t depth, const Player& p, int32_t total) {
	civ3::players::split_treasury(c, depth, p.gold_key(), p.gold_rest(), total);
}

int32_t draw(Cpu& c, uint32_t depth, uint32_t limit) {
	return civ3::direct_at<civ3::random::draw>(c, depth, civ3::the_game(c).random(), limit) & 0xffff;
}
bool has_trait(Cpu& c, uint32_t depth, const Player& p, uint32_t trait) {
	return static_cast<uint8_t>(civ3::virtual_at(c, depth, civ_of(c, p.race()).addr, 0, {trait})) != 0;
}

// The tribe a hut's message names: the first not in use of the 15 of the
// player's civilization's culture group, from one drawn, or none.
int32_t hut_tribe(Cpu& c, uint32_t depth, const Player& p) {
	const int32_t from = draw(c, depth, tribes_per_group);
	const int32_t base = civ_of(c, p.race()).culture_group() * int32_t{tribes_per_group};
	for (int32_t k = 0; k < int32_t{tribes_per_group}; ++k) {
		const int32_t tribe = plus(base, (k + from) % int32_t{tribes_per_group});
		if (!Field<uint8_t>(c.mem, civ3::globals::game + tribes_used + u32(tribe))) return tribe == -1 ? no_tribe : tribe;
	}
	return no_tribe;
}

// The quotient of the game's cities by the other players in it, which a
// game of one player divides by none.
int32_t cities_each(Cpu& c, uint32_t depth) {
	const Game game = civ3::the_game(c);
	const int32_t total = game.city_count();
	const auto players = static_cast<int32_t>(civ3::call_at(c, depth, civ3_count_bits, {game.player_bits()}));
	if (players == 1 || (total == INT32_MIN && players == 0)) civ3::divide_error(c, "player_hut_outcome");
	return total / (players - 1);
}

} // namespace

namespace civ3::players {

int32_t hut_kind(rc::Cpu& c, Player p) {
	static constexpr uint32_t levels = 9;
	const int32_t r = draw(c, 0, kind_draw);
	const int32_t level = plus(p.difficulty(), has_trait(c, 0, p, trait_2) ? 0 : 1);
	if (level < 0 || level >= int32_t{levels}) return nothing;
	const auto odds = [&](uint32_t table) {
		return Field<int32_t>(c.mem, globals::hut_odds + 4 * (table * levels + u32(level)));
	};
	if (!(the_game(c).flags() & no_hut_cities) && r < odds(0)) return city;
	if (r < odds(1)) return tech;
	if (r < odds(2)) return gold;
	if (r < odds(3)) return settler;
	if (r < odds(4)) return map_around;
	if (r < odds(5)) return unit;
	return odds(6);
}

// The offsets are locals near the top of the frame (the original's are 4
// lower).
void hut_outcome(rc::Cpu& c, Player p, int32_t x, int32_t y, int32_t kind, gaddr<uint8_t> done, Unit u) {
	constexpr uint32_t depth = 0x38;
	const uint32_t dx = c.esp - 0x20, dy = dx + 4;
	const Map map = the_map(c);
	const auto again = [&] { kind = static_cast<int32_t>(call_method(c, civ3_player_hut_kind, p.addr)); };
	const auto message = [&](std::initializer_list<uint32_t> args) {
		call_at(c, depth, civ3_main_screen_hut_message, args);
		rc::wr8(c.mem, done.addr, 1);
	};
	const int32_t landmass = static_cast<int16_t>(tile_call(c, depth, tile_there(c, depth, x, y), Tile::get_landmass));
	tile_call(c, depth, tile_there(c, depth, x, y), Tile::is_water);
	call_at(c, depth, civ3_find_nearest_city, {u32(x), u32(y), u32(p.id()), u32(landmass), none, none, 0});
	if (the_game(c).flags() & no_hut_cities && kind == city) again();
	const uint32_t at = u32(x), up = u32(y);
	while (!rc::rd8(c.mem, done.addr)) {
		switch (kind) {
		case gold: {
			if (static_cast<int32_t>(tile_call(c, depth, tile_there(c, depth, x, y), Tile::get_resource)) != -1) {
				again();
				break;
			}
			const int32_t amount = the_game(c).turn() >= late_turn ? late_gold : early_gold;
			set_gold(c, depth, p, plus(plus(p.gold_rest(), amount), p.gold_key()));
			const int32_t resource = Field<int32_t>(c.mem, globals::scenario_default_money_resource);
			if (resource != -1) {
				tile_call(c, depth, tile_there(c, depth, x, y), Tile::set_resource, {u32(resource)});
				const int32_t r = Field<int32_t>(c.mem, globals::scenario_default_money_resource);
				const uint32_t count = method_at(c, depth, civ3_map_resource_count, map.addr, {u32(r)});
				method_at(c, depth, civ3_map_set_resource_count, map.addr, {u32(r), count + 1});
			}
			sound(c, depth, p, sound_gold);
			message({globals::main_screen, u32(p.id()), at, up, u32(hut_tribe(c, depth, p)), gold, u32(amount)});
			break;
		}
		case map_around: {
			for (int32_t k = 1; k < map_tiles; ++k) {
				direct_at<map::neighbor_offset>(c, depth, k, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
				const int32_t nx = direct_at<map::wrap_x>(c, depth, map, plus(static_cast<int32_t>(rc::rd32(c.mem, dx)), x));
				const int32_t ny = direct_at<map::wrap_y>(c, depth, map, plus(static_cast<int32_t>(rc::rd32(c.mem, dy)), y));
				if (!on_map(map, nx, ny)) continue;
				if (static_cast<int16_t>(tile_call(c, depth, tile_there(c, depth, nx, ny), Tile::get_landmass)) != landmass &&
				    static_cast<int32_t>(tile_call(c, depth, tile_there(c, depth, nx, ny), Tile::terrain_type)) != coast)
					continue;
				if (draw(c, depth, map_draw)) direct_at<reveal_tile>(c, depth, p, nx, ny);
			}
			Field<uint8_t>(c.mem, globals::sight_redraw) = 1;
			sound(c, depth, p, sound_hut);
			message({globals::main_screen, u32(p.id()), at, up, u32(hut_tribe(c, depth, p)), map_around});
			break;
		}
		case city: {
			if (!has_trait(c, depth, p, trait_2) || p.city_count() > cities_each(c, depth) ||
			    Field<int32_t>(c.mem, globals::nearest_city_distance) < city_unknown_least || p.city_count() == 0 ||
			    !call_method(c, civ3_game_city_site_value, globals::game, {at, up, u32(p.id()), 0, 0}) ||
			    the_game(c).flags() & no_hut_cities) {
				again();
				break;
			}
			const City made = direct_at<create_city>(c, depth, p, x, y, -1, -1, gaddr<const char>(0), true);
			if (multiplayer(c, depth)) {
				method_at(c, depth, civ3_mp_send_city, globals::mp_object, {u32(made.id()), 0});
				if (int32_t{made.owner()} == screen_player(c)) {
					method_at(c, depth, civ3_mp_send_city_owner, globals::mp_object, {u32(made.id()), u32(screen_player(c))});
					method_at(c, depth, civ3_mp_send_city_name, globals::mp_object, {made.addr, made.name().addr});
				}
			}
			if (!made) {
				again();
				break;
			}
			if (the_game(c).turn() > late_turn)
				method_at(c, depth, civ3_city_add_population, made.addr, {u32(draw(c, depth, people_draw)), none});
			if (on_screen(c, depth, x, y) && screen_explored(c, depth, x, y))
				method_at(c, depth, civ3_main_screen_draw_tile, globals::main_screen, {at, up, 3, 0});
			sound(c, depth, p, sound_hut);
			message({globals::main_screen, u32(p.id()), at, up, u32(hut_tribe(c, depth, p)), city});
			break;
		}
		case nothing:
			message({globals::main_screen, u32(p.id()), at, up, u32(hut_tribe(c, depth, p)), nothing});
			break;
		case settler: {
			if (plus(p.units_in_production()[13], p.units_by_strategy()[13]) > 0 || p.city_count() > cities_each(c, depth)) {
				again();
				break;
			}
			const auto made = method_at(c, depth, civ3_player_spawn_unit, p.addr,
			                            {u32(Field<int32_t>(c.mem, globals::scenario_start_unit_1)), at, up, none, none, 0, 0, none});
			if (!made) {
				again();
				break;
			}
			sound(c, depth, p, sound_hut);
			const int32_t type = Field<int32_t>(c.mem, globals::scenario_start_unit_1);
			const int32_t tribe = hut_tribe(c, depth, p);
			message({globals::main_screen, u32(p.id()), at, up, u32(tribe), settler, type_of(c, type).name().addr});
			break;
		}
		case unit: {
			const int32_t type = direct_at<hut_unit_type>(c, depth, p, static_cast<int32_t>(at), static_cast<int32_t>(up));
			if (type == Field<int32_t>(c.mem, globals::scenario_unit_type_count)) {
				again();
				break;
			}
			const Unit made{c, method_at(c, depth, civ3_player_spawn_unit, p.addr, {u32(type), at, up, none, none, 0, 0, none})};
			if (!made) {
				again();
				break;
			}
			made.experience() = 0;
			sound(c, depth, p, sound_hut);
			message({globals::main_screen, u32(p.id()), at, up, u32(hut_tribe(c, depth, p)), unit, type_of(c, type).name().addr});
			break;
		}
		case tech: {
			if (p.era() > 0) {
				again();
				break;
			}
			int32_t best = -1, researching = -1, best_score = INT32_MAX;
			const auto count = [&] { return Field<int32_t>(c.mem, globals::scenario_tech_count).get(); };
			for (int32_t t = 0; t < count(); ++t) {
				if (t == -1 || t == count()) continue;
				const uint32_t known = static_cast<uint32_t>(the_game(c).per_tech_1()[u32(t)].get());
				if (known & bit(p.id()) || t >= count()) continue;
				const int32_t era = tech_of(c, t).era();
				if (era > p.era() || era == -1) continue;
				bool ready = true;
				for (uint32_t k = 0; k < 4 && ready; ++k)
					ready = direct_at<has_tech>(c, depth, p, tech_of(c, t).prerequisites()[k]);
				if (!ready || tech_of(c, t).era() > most_tech_era) continue;
				multiplayer(c, depth);
				if (p.research() == t) {
					researching = t;
					continue;
				}
				if (t >= 0 && t < count()) {
					int32_t deepest = least_depth;
					for (uint32_t k = 0; k < 4; ++k) {
						const int32_t d = direct_at<tech_chain_depth>(c, depth, p, tech_of(c, t).prerequisites()[k], 1);
						if (d > deepest) deepest = d;
					}
					if (deepest > most_depth) continue;
				}
				const int32_t chance = draw(c, depth, tech_draw);
				const int32_t score = plus(static_cast<int32_t>(virtual_at(c, depth, p.addr, tech_liking, {u32(t), 0, 0})), chance);
				if (score < best_score) {
					best = t;
					best_score = score;
				}
			}
			if (best == -1) best = researching;
			if (best == -1) {
				again();
				break;
			}
			sound(c, depth, p, sound_hut);
			const int32_t tribe = hut_tribe(c, depth, p);
			call_at(c, depth, civ3_main_screen_hut_message,
			        {globals::main_screen, u32(p.id()), at, up, u32(tribe), tech, tech_of(c, best).name().addr, u32(best)});
			if (multiplayer(c, depth))
				method_at(c, depth, civ3_mp_unlock_technology, globals::mp_object, {u32(p.id()), u32(best), 0, 1, 1});
			else
				direct_at<players::unlock_technology>(c, depth, p, best, 0, 1, 1);
			rc::wr8(c.mem, done.addr, 1);
			break;
		}
		case barbarians: {
			if (has_trait(c, depth, p, trait_2) || Field<int32_t>(c.mem, globals::nearest_city_steps) < barbarian_city_distance ||
			    p.city_count() == 0 || p.military_unit_count() == 0 || (u && direct_at<units::has_ability>(c, depth, u, no_barbarians))) {
				again();
				break;
			}
			const int32_t tribe = hut_tribe(c, depth, p);
			int32_t spawned = 0, left = barbarian_units, type = 0;
			for (int32_t k = 1; k < 9; ++k) {
				const int32_t direction = plus(the_game(c).turn(), k) % 8 + 1;
				direct_at<map::neighbor_offset>(c, depth, direction, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
				const int32_t nx = direct_at<map::wrap_x>(c, depth, map, plus(x, static_cast<int32_t>(rc::rd32(c.mem, dx))));
				const int32_t ny = direct_at<map::wrap_y>(c, depth, map, plus(y, static_cast<int32_t>(rc::rd32(c.mem, dy))));
				if (!on_map(map, nx, ny)) continue;
				if (static_cast<uint8_t>(tile_call(c, depth, tile_there(c, depth, nx, ny), Tile::is_water))) continue;
				if (direct_at<map::holder_at>(c, depth, nx, ny, -1, true) != -1) continue;
				if (!draw(c, depth, u32(left < 1 ? 1 : left))) continue;
				type = Field<int32_t>(c.mem, globals::scenario_basic_barbarian);
				const Unit made{c, method_at(c, depth, civ3_player_spawn_unit, globals::players,
				                             {u32(type), u32(nx), u32(ny), u32(tribe), none, 0, 0, none})};
				if (!made) continue;
				made.experience() = 0;
				spawned += 1;
				left -= 1;
				method_at(c, depth, civ3_main_screen_redraw_explored_tile, globals::main_screen, {u32(nx), u32(ny)});
			}
			if (!spawned) {
				again();
				break;
			}
			sound(c, depth, p, sound_hut);
			message({globals::main_screen, u32(p.id()), at, up, u32(tribe), barbarians, type_of(c, type).name().addr});
			break;
		}
		default:
			break;
		}
	}
}

// The flag of the outcome is the x argument's slot.
void take_goody_hut(rc::Cpu& c, Player p, int32_t x, int32_t y, Unit u) {
	constexpr uint32_t depth = 0x14;
	const uint32_t done = c.esp + 4;
	if (p.id() == 0) return;
	tile_call(c, depth, tile_there(c, depth, x, y), Tile::clear_flags, {0, hut_bit, none, none});
	if (on_screen(c, depth, x, y) && screen_explored(c, depth, x, y))
		method_at(c, depth, civ3_main_screen_redraw_explored_tile, globals::main_screen, {u32(x), u32(y)});
	rc::wr8(c.mem, done, 0);
	const int32_t kind = u ? static_cast<int32_t>(method_at(c, depth, civ3_player_hut_kind, p.addr)) : city;
	method_at(c, depth, civ3_player_hut_outcome, p.addr, {u32(x), u32(y), u32(kind), done, u.addr});
	if (p.id() == screen_player(c)) call_at(c, depth, civ3_advisor_close);
}

void capture_camp(rc::Cpu& c, Player p, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0xc;
	set_gold(c, depth, p, plus(plus(p.gold_key(), p.gold_rest()), camp_gold));
	if (screen_player(c) == p.id()) {
		const int16_t tribe = static_cast<int16_t>(tile_call(c, depth, tile_there(c, depth, x, y), Tile::get_barbarian_tribe));
		const uint32_t names = rc::rd32(c.mem, Field<uint32_t>(c.mem, globals::scenario_civilizations) + 0x14);
		text_param(c, depth, 0, names + u32(int32_t{tribe}) * 0x18);
		method_at(c, depth, civ3_main_screen_map_message, globals::main_screen,
		          {u32(x), u32(y), globals::str_capture_barbarian, 0});
		call_at(c, depth, civ3_play_sound_effect, {sound_gold});
	}
	tile_call(c, depth, tile_there(c, depth, x, y), Tile::clear_flags, {0, camp_bit, none, none});
	const int16_t tribe = static_cast<int16_t>(tile_call(c, depth, tile_there(c, depth, x, y), Tile::get_barbarian_tribe));
	Field<uint8_t>(c.mem, globals::game + tribes_used + u32(int32_t{tribe})) = 0;
	tile_call(c, depth, tile_there(c, depth, x, y), Tile::set_barbarian_tribe, {none});
	if (on_screen(c, depth, x, y) && screen_explored(c, depth, x, y)) Field<uint8_t>(c.mem, globals::map_redraw) = 1;
}

void spawn_at_capital(rc::Cpu& c, Player p, int32_t type) {
	const Game game = the_game(c);
	if (!(game.player_bits() & bit(p.id())) || !(game.flags() & flag_games)) return;
	if (p.city_count() <= 0) {
		p.victory_points()[1] += 1;
		return;
	}
	const City capital{c.mem, IdList(c, globals::city_list).object(p.capital())};
	call_method(c, civ3_player_spawn_unit, p.addr,
	            {u32(type), u32(int32_t{capital.x()}), u32(int32_t{capital.y()}), none, none, 0, 0, none});
}

// From a random type on (the game's draw of the count), each type in steps
// of 3 (or 1 where 3 divides the count): one not of ability 0 that the
// barbarians and the player's civilization have, of the tile's class (sea
// on water), of the player's era (a type without a tech of the first), and
// that every other player in the game has or can build. The count where
// none is.
int32_t hut_unit_type(rc::Cpu& c, Player p, int32_t x, int32_t y) {
	const Map map = the_map(c);
	const int32_t cls = static_cast<uint8_t>(direct<map::tile>(c, map, static_cast<int32_t>(
		(u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF)).call_virtual(c, Tile::is_water)) ? 1 : 0;
	const auto count = [&] { return Field<int32_t>(c.mem, globals::scenario_unit_type_count).get(); };
	const int32_t step = count() % 3 != 0 ? 3 : 1;
	int32_t t = direct<random::draw>(c, the_game(c).random(), u32(count())) & 0xffff;
	for (int32_t k = 0; k < count(); ++k) {
		const auto type = Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(t)];
		bool fits = !direct<biq::unit_type::has_ability>(c, type, 0) && (type.available_to() & 1) &&
		            (type.available_to() & 1u << (u32(p.race().get()) & 31)) && type.unit_class() == cls;
		if (fits) {
			const int32_t tech = type.required_tech();
			fits = p.era() == (tech == -1 ? 0 : tech_of(c, tech).era());
		}
		if (fits) {
			int32_t players = 0, have = 0;
			for (uint32_t k2 = 1; k2 < Player::count; ++k2) {
				const Player q = player(c, k2);
				if (!(the_game(c).player_bits() & 1u << (u32(q.id().get()) & 31))) continue;
				++players;
				const int16_t n = q.unit_type_counts()[u32(t)];
				if (n > 0) have += n;
				else if (static_cast<uint8_t>(method_at(c, 0, civ3_player_can_build_unit, q.addr, {u32(t), 1, 0}))) ++have;
			}
			if (have >= players && players > 0) return t;
		}
		t = static_cast<int32_t>(u32(t) + u32(step)) % count();
	}
	return count();
}

// `depth` plus the longest chain of prerequisites under a tech: `depth`
// itself for a tech outside the scenario's, such as none (-1).
int32_t tech_chain_depth(rc::Cpu& c, Player p, int32_t tech, int32_t depth) {
	if (tech < 0 || tech >= Field<int32_t>(c.mem, globals::scenario_tech_count)) return depth;
	int32_t deepest = -9999;
	for (uint32_t k = 0; k < 4; ++k) {
		const int32_t d = direct<tech_chain_depth>(c, p, tech_of(c, tech).prerequisites()[k], plus(depth, 1));
		if (d > deepest) deepest = d;
	}
	return deepest;
}

} // namespace civ3::players

namespace civ3::units {

bool can_pillage(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	if (u.status() & has_attacked && !type_or_army_has(c, 0, u, blitz)) return false;
	if (direct<tile::has_city>(c, tile_there(c, 0, x, y))) return false;
	if (direct<tile::has_colony>(c, tile_there(c, 0, x, y))) return false;
	// The buildings alone (airfield, radar tower, outpost) leave nothing to pillage.
	return (tile_call(c, 0, tile_there(c, 0, x, y), Tile::get_overlays, {0}) & pillageable) != 0;
}

void destroy_tile_improvements(rc::Cpu& c, Unit u, bool bombard, int32_t x, int32_t y, int32_t player) {
	constexpr uint32_t depth = 0x14;
	const auto map_message = [&](uint32_t key) {
		method_at(c, depth, civ3_main_screen_map_message, globals::main_screen, {u32(x), u32(y), key, 1});
	};
	if (bombard && !direct_at<fighter::bombard_roll>(c, depth, the_fighter(c), u, x, y)) {
		method_at(c, depth, civ3_unit_bombard_animation, u.addr, {u32(x), u32(y), 0});
		if (u.owner() != screen_player(c) && player != screen_player(c)) return;
		const bool own = u.owner() == screen_player(c);
		if (type_of(c, u.type()).unit_class() == air)
			map_message(own ? globals::str_bomb_failed : globals::str_their_bomb_failed);
		else
			map_message(own ? globals::str_bombard_failed : globals::str_their_bombard_failed);
		return;
	}
	method_at(c, depth, civ3_player_count_aggression, player_of(c, u.owner()).addr, {u32(player), aggression_pillage});
	const Tile t = tile_there(c, depth, x, y);
	const auto overlays = [&] { return tile_call(c, depth, t, Tile::get_overlays, {0}); };
	if (static_cast<uint8_t>(tile_call(c, depth, t, Tile::has_barricade, {0}))) {
		// A barricade falls back to a fortress; the rest stays.
		const uint32_t kept = overlays();
		tile_call(c, depth, t, Tile::clear_flags, {0, pillaged, u32(x), u32(y)});
		tile_call(c, depth, t, Tile::set_flags, {0, (kept & ~barricade_bit) | fortress_bit, u32(x), u32(y)});
	} else if (static_cast<uint8_t>(tile_call(c, depth, t, Tile::has_railroad, {0}))) {
		tile_call(c, depth, t, Tile::clear_flags, {0, railroad_bit, u32(x), u32(y)});
	} else if (overlays() & land_improvements) {
		tile_call(c, depth, t, Tile::clear_flags, {0, land_improvements, u32(x), u32(y)});
	} else {
		if (static_cast<uint8_t>(tile_call(c, depth, t, Tile::has_airfield, {0}))) {
			const auto id = static_cast<int16_t>(tile_call(c, depth, t, Tile::get_building));
			if (const uint32_t base = IdList(c, globals::airbase_list).object(id))
				method_at(c, depth, civ3_airfield_remove, base, {1});
		}
		if (static_cast<uint8_t>(tile_call(c, depth, t, Tile::has_outpost, {0})))
			method_at(c, depth, civ3_map_remove_outpost, the_map(c).addr, {u32(x), u32(y)});
		if (static_cast<uint8_t>(tile_call(c, depth, t, Tile::has_radar, {0})))
			method_at(c, depth, civ3_map_remove_radar_tower, the_map(c).addr, {u32(x), u32(y)});
		tile_call(c, depth, t, Tile::clear_flags, {0, pillaged, u32(x), u32(y)});
	}
	const int32_t owner_id = of_player<int32_t>(c, globals::players_id, u.owner());
	if (tile_there(c, depth, x, y).explored() & bit(owner_id))
		direct_at<players::reveal_tile>(c, depth, player_of(c, u.owner()), x, y);
	method_at(c, depth, civ3_unit_bombard_animation, u.addr, {u32(x), u32(y), 1});
	if ((u.owner() == screen_player(c) || player == screen_player(c)) && bombard) {
		const bool own = u.owner() == screen_player(c);
		if (type_of(c, u.type()).unit_class() == air)
			map_message(own ? globals::str_bomb_succeeded : globals::str_their_bomb_succeeded);
		else
			map_message(own ? globals::str_bombard_succeeded : globals::str_their_bombard_succeeded);
	}
	if (player > 0 && player != u.owner() && player == screen_player(c)) {
		const City near{c.mem, call_at(c, depth, civ3_find_nearest_city,
		                               {u32(x), u32(y), none, none, none, u32(screen_player(c)), 0})};
		if (near) {
			text_param(c, depth, 0, method_at(c, depth, civ3_player_civ_noun, player_of(c, u.owner()).addr));
			text_param(c, depth, 1, near.name().addr);
			text_param(c, depth, 2, method_at(c, depth, civ3_player_civ_adjective, player_of(c, u.owner()).addr));
			map_message(bombard ? globals::str_have_arty_destroyed : globals::str_have_destroyed);
		}
	}
	if (on_screen(c, depth, x, y) && screen_explored(c, depth, x, y)) Field<uint8_t>(c.mem, globals::map_redraw) = 1;
	if (bombard && type_of(c, u.type()).creates_craters() && !(overlays() & pillaged))
		tile_call(c, depth, t, Tile::set_flags, {0, overlays() | craters_bit, u32(x), u32(y)});
}



void attack_tile(rc::Cpu& c, Unit u, int32_t x, int32_t y, bool bombard) {
	constexpr uint32_t depth = 0x14;
	const Tile t = tile_there(c, depth, x, y);
	if (direct_at<tile::has_city>(c, depth, t) || direct_at<tile::has_colony>(c, depth, t)) return;
	const int32_t territory = static_cast<uint8_t>(tile_call(c, depth, t, Tile::get_territory));
	if (territory > 0) {
		if (!multiplayer(c, depth) && !direct_at<confirm_war>(c, depth, u, territory, true)) return;
		if (multiplayer(c, depth) && (the_game(c).human_players() & bit(of_player<int32_t>(c, globals::players_id, u.owner()))))
			direct_at<players::declare_war>(c, depth, player_of(c, u.owner()), territory, 0);
		direct_at<may_declare_war>(c, depth, u, territory, true);
	} else {
		// Outside anyone's territory, each player near the tile counts it.
		for (int32_t p = 1; p < int32_t{Player::count}; ++p) {
			if (!(the_game(c).player_bits() & bit(of_player<int32_t>(c, globals::players_id, p))) || p == u.owner()) continue;
			if (static_cast<uint8_t>(method_at(c, depth + 4, civ3_map_territory_near, the_map(c).addr, {u32(x), u32(y), u32(p)})))
				player_of(c, p).relations()[u32(u.owner())][Player::incidents] += 1;
		}
	}
	const int32_t kind = type_of(c, u.type()).unit_class();
	if (kind == air && direct_at<try_flying_over_tile>(c, depth, u, x, y)) return;
	if (kind == air) {
		if (static_cast<uint8_t>(method_at(c, depth, civ3_main_screen_watches_unit_at, globals::main_screen, {u32(x), u32(y), u.addr})))
			method_at(c, depth, civ3_unit_animate_strike, u.addr, {u32(x), u32(y)});
	} else {
		const int32_t screen = screen_player(c);
		const Game game = the_game(c);
		if (multiplayer(c, depth)) game.debug_bits() &= ~0x0cu;
		const bool seen = (game.debug_bits() & 8) || direct_at<players::sees_tile>(c, depth, player_of(c, screen), u.x(), u.y()) ||
		                  (of_player<uint32_t>(c, globals::players_contact + 4 * u32(u.owner()), screen) & Player::military_map);
		if (seen && (method_at(c, depth, civ3_game_preferences_for, globals::game, {u32(kind)}) & watch_captures) &&
		    !multiplayer(c, depth)) {
			method_at(c, depth, civ3_main_screen_show_tile, globals::main_screen, {u32(x), u32(y)});
			u.unknown_1dc() = 1;
			const uint32_t facing = method_at(c, depth, civ3_map_direction, globals::unit_art, {u32(minus(x, u.x())), u32(minus(y, u.y()))});
			method_at(c, depth, civ3_unit_play_attack_animation, u.addr, {facing});
			u.unknown_1dc() = 0;
		}
	}
	// It spends all its moves on a barricade and a road move's elsewhere; an
	// army spends them only on a barricade.
	const auto barricade = [&] { return static_cast<uint8_t>(tile_call(c, depth, t, Tile::has_barricade, {0})) != 0; };
	if (!type_has(c, depth, u.type(), army) || barricade()) {
		u.status() |= has_attacked;
		if (barricade())
			u.moves_used() = direct_at<max_move_points>(c, depth, u);
		else
			u.moves_used() = plus(u.moves_used(), Field<int32_t>(c.mem, globals::scenario_road_movement_rate));
	}
	if (!(tile_call(c, depth, t, Tile::get_overlays, {0}) & pillaged)) {
		method_at(c, depth, civ3_unit_bombard_animation, u.addr, {u32(x), u32(y), 0});
		return;
	}
	if (!multiplayer(c, depth)) {
		direct_at<destroy_tile_improvements>(c, depth, u, bombard, x, y, territory);
		return;
	}
	if (static_cast<uint8_t>(method_at(c, depth, civ3_is_multiplayer_host, globals::mp_host)))
		method_at(c, depth, civ3_mp_send_pillage, globals::mp_object, {u32(u.id()), u32(bombard), u32(x), u32(y), u32(territory)});
}


// The walk's next slot is a local of the frame, at 0x20 below the entry
// esp; the calls are below a frame a dword shorter than the original's.
uint8_t capture_units(rc::Cpu& c, Unit u, int32_t x, int32_t y, int32_t player) {
	constexpr uint32_t depth = 0x38;
	const uint32_t next = c.esp - 0x20;
	const Game game = the_game(c);
	// The player of a race, the whole of eax but in a flag's return, which
	// takes its low byte.
	const auto race_player = [&](int32_t race) {
		const uint32_t civ = Field<uint32_t>(c.mem, globals::scenario_civilizations) +
		                     u32(race) * u32(sizeof(biq::CivilizationLayout));
		return static_cast<int32_t>(method_at(c, depth, civ3_race_player, civ));
	};
	const auto captive_player = [&](const Unit& v) {
		return v.captive_race() == -1 ? -1 : int32_t{static_cast<int8_t>(race_player(v.captive_race()))};
	};
	const auto flag = [&](const Unit& v) { return direct_at<has_ability>(c, depth, v, flag_ability); };
	const auto spawn = [&](int32_t owner, int32_t type, int32_t race) {
		return method_at(c, depth, civ3_player_spawn_unit, player_of(c, owner).addr,
		                 {u32(type), u32(x), u32(y), none, none, 1, 0, u32(race)});
	};
	const auto replay = [&](int32_t who) {
		method_at(c, depth, civ3_replay_add, globals::replay, {replay_flag, u32(who), u32(u.x()), u32(u.y()), 0, 0});
	};
	const auto at_capital = [&](int32_t who, int32_t type) {
		method_at(c, depth, civ3_player_spawn_at_capital, player_of(c, who).addr, {u32(type)});
	};
	// The battle's animation of a unit of a kind, where the screen player
	// watches: the network game's queue, or played here with the unit
	// facing the attacker.
	const auto animate = [&](const Unit& v, int32_t kind) {
		if (multiplayer(c, depth)) {
			mp::queue_animation(c, v.id(), kind, -1, import_at(c, depth, imports::timeGetTime));
			return;
		}
		method_at(c, depth, civ3_main_screen_show_tile, globals::main_screen, {u32(v.x()), u32(v.y())});
		Field<uint8_t>(c.mem, globals::animating) = 1;
		v.unknown_1dc() = 1;
		v.animation().direction() = static_cast<int32_t>(method_at(
			c, depth, civ3_map_direction, globals::unit_art, {u32(minus(u.x(), v.x())), u32(minus(u.y(), v.y()))}));
		method_at(c, depth, civ3_animator_play_unit, globals::animator, {v.addr, u32(kind), 0});
		v.unknown_1dc() = 0;
		Field<uint8_t>(c.mem, globals::animating) = 0;
	};
	const auto watched = [&](const Unit& v, bool art) {
		return screen_sees(c, depth, v.x(), v.y()) &&
		       method_at(c, depth, civ3_game_preferences_for, globals::game, {u32(type_of(c, u.type()).unit_class())}) &
		           watch_captures &&
		       (!art || static_cast<uint8_t>(method_at(c, depth, civ3_animation_info_has, v.animation().info().get(),
		                                               {kind_captured})));
	};
	const auto walk = [&](auto&& each) {
		if (!in_bounds(c, depth, x, y)) return;
		const Stack units{c, next};
		for (int32_t id = units.first(direct_at<map::tile_at>(c, depth, x, y), depth); id != -1; id = units.after())
			each(id);
	};
	uint8_t nothing_captured = 1;
	Unit dying{c, 0};
	// The flags of a flag game the units of `player` carry go home.
	if (game.flags() & flag_games) {
		walk([&](int32_t id) {
			const Unit v = unit_by_id(c, id);
			if (!v || v.owner() != player || v.captive_race() == -1) return;
			if (static_cast<uint8_t>(tile_call(c, depth, tile_there(c, depth, x, y), Tile::is_water))) {
				const int32_t ux = u.x(), uy = u.y();
				method_at(c, depth, civ3_replay_add, globals::replay, {replay_flag, u32(captive_player(v)), u32(ux), u32(uy), 0, 0});
				const int16_t type = v.captive_type();
				at_capital(captive_player(v), type);
			} else {
				const Unit made{c, method_at(c, depth, civ3_player_spawn_unit, player_of(c, player).addr,
				                             {u32(int32_t{v.captive_type()}), u32(u.x()), u32(u.y()), none, none, 1, 0, none})};
				if (made) made.race() = v.captive_race();
			}
			v.captive_race() = -1;
			v.captive_type() = -1;
		});
	}
	bool several_captured = false, several_destroyed = false;
	int32_t captured = -1, destroyed = -1;
	walk([&](int32_t id) {
		const Unit v = unit_by_id(c, id);
		if (!v || v.owner() != player || u.owner() == player) return;
		if (direct_at<defence_strength>(c, depth, v) != 0 && type_of(c, v.type()).unit_class() != air) return;
		const auto count_captured = [&](int32_t type) {
			if (captured == -1)
				captured = type;
			else
				several_captured = true;
		};
		// A capture into units of the attacker's: of the unit's type, or
		// the RULE section's captured unit for each of its population cost.
		const auto capture = [&](bool art) {
			nothing_captured = 0;
			count_captured(v.type());
			if (watched(v, art)) animate(v, kind_captured);
			spawn(u.owner(), v.type(), v.race());
		};
		[&] {
			if (u.owner() == 0) return;
			const bool water = static_cast<uint8_t>(tile_call(c, depth, tile_there(c, depth, x, y), Tile::is_water));
			if (water && type_of(c, v.type()).unit_class() != UnitType::sea) {
				if (!(game.flags() & flag_games) || !flag(v)) return;
				replay(race_player(v.race()));
				at_capital(race_player(v.race()), v.type());
				return;
			}
			if (game.flags() & capture_the_flag && flag(v)) {
				if (v.race() == of_player<int32_t>(c, globals::players_race, u.owner()) &&
				    !Field<uint8_t>(c.mem, globals::game_setup_capture_any_flag)) {
					replay(u.owner());
					at_capital(u.owner(), v.type());
					return;
				}
				capture(true);
				return;
			}
			if (game.flags() & return_the_flag && flag(v)) {
				if (!Field<uint8_t>(c.mem, globals::game_setup_capture_any_flag)) {
					const biq::GameSetup setup(c, globals::game_setup);
					const auto alliance = [&](int32_t p) {
						return direct_at<biq::game_setup::civ_alliance>(c, depth, setup, of_player<int32_t>(c, globals::players_race, p));
					};
					bool same;
					if (!alliance(v.owner())) {
						same = of_player<int32_t>(c, globals::players_race, v.owner()) ==
						       of_player<int32_t>(c, globals::players_race, u.owner());
					} else {
						const int32_t theirs = of_player<int32_t>(c, globals::players_race, v.owner());
						const int32_t ours = alliance(u.owner());
						same = direct_at<biq::game_setup::civ_alliance>(c, depth, setup, theirs) == ours;
					}
					if (!same) {
						replay(u.owner());
						at_capital(v.owner(), v.type());
						return;
					}
				}
				capture(true);
				return;
			}
			if (direct_at<defence_strength>(c, depth, v) != 0) return;
			if (type_of(c, v.type()).population_cost() > 0) {
				nothing_captured = 0;
				if (watched(v, false)) animate(v, kind_captured);
				for (int32_t k = 0; k < type_of(c, v.type()).population_cost(); ++k) {
					count_captured(v.type());
					spawn(u.owner(), Field<int32_t>(c.mem, globals::scenario_captured_unit), v.race());
				}
				return;
			}
			if (!static_cast<uint8_t>(method_at(c, depth, civ3_player_can_build_unit, player_of(c, u.owner()).addr,
			                                    {u32(v.type()), 1, 0})))
				return;
			if (type_or_army_has(c, depth, v, leader_ability_10) || type_has(c, depth, v.type(), army) ||
			    direct_at<has_ability>(c, depth, v, great_leader))
				return;
			capture(true);
		}();
		// What follows each: a flag of the barbarians' back at its
		// civilization's capital, the count of what was destroyed, its
		// death's animation and the unit's end.
		if (u.owner() == 0 && game.flags() & flag_games && flag(v) &&
		    Field<int32_t>(c.mem, globals::game_setup_respawn_flag) == 1)
			at_capital(race_player(v.race()), v.type());
		if (destroyed == -1) {
			if (!(game.flags() & flag_games) || !flag(v)) destroyed = v.type();
		} else {
			several_destroyed = true;
		}
		const bool shown = screen_sees(c, depth, v.x(), v.y()) && captured == -1 &&
		                   !type_or_army_has(c, depth, v, leader_ability_10) &&
		                   !type_or_army_has(c, depth, v, tactical_missile) &&
		                   method_at(c, depth, civ3_game_preferences_for, globals::game,
		                             {u32(type_of(c, u.type()).unit_class())}) & watch_captures;
		if (multiplayer(c, depth)) {
			if (dying) mp::queue_animation(c, dying.id(), kind_death, u.owner(), import_at(c, depth, imports::timeGetTime));
			dying = v;
		} else if (shown) {
			method_at(c, depth, civ3_main_screen_show_tile, globals::main_screen, {u32(v.x()), u32(v.y())});
			Field<uint8_t>(c.mem, globals::animating) = 1;
			v.unknown_1dc() = 1;
			v.animation().direction() = static_cast<int32_t>(method_at(
				c, depth, civ3_map_direction, globals::unit_art, {u32(minus(u.x(), v.x())), u32(minus(u.y(), v.y()))}));
			method_at(c, depth, civ3_animator_play_unit, globals::animator, {v.addr, kind_death, 0});
			v.unknown_1dc() = 0;
			Field<uint8_t>(c.mem, globals::animating) = 0;
		}
		method_at(c, depth, civ3_player_count_aggression, player_of(c, u.owner()).addr, {u32(v.owner()), 1});
		if (!multiplayer(c, depth)) method_at(c, depth, civ3_unit_despawn, v.addr, {u32(u.owner()), 0, 0, 0, 0, 0, 0});
	});
	if (multiplayer(c, depth)) {
		if (dying) {
			const uint32_t now = import_at(c, depth, imports::timeGetTime);
			const auto facing = static_cast<uint32_t>(method_at(
				c, depth, civ3_map_direction, globals::unit_art,
				{u32(minus(dying.x(), u.x())), u32(minus(dying.y(), u.y()))}));
			mp::queue_animation(c, dying.id(), kind_death, u.owner(), now, 2, u32(u.id()), facing);
			nothing_captured = 0;
		} else if (static_cast<uint8_t>(method_at(c, depth, civ3_is_multiplayer_host, globals::mp_host))) {
			const City city = direct_at<map::city_at>(c, depth, x, y);
			if (city) {
				if (const City listed{c.mem, IdList(c, globals::city_list).object(city.id())})
					Field<uint8_t>(c.mem, globals::mp_city_flags + u32(listed.id())) = 0;
			}
			const uint32_t facing = method_at(c, depth, civ3_map_direction, globals::unit_art,
			                                  {u32(minus(x, u.x())), u32(minus(y, u.y()))});
			method_at(c, depth, civ3_mp_send_capture, globals::mp_object, {u.addr, facing});
			nothing_captured = 0;
		}
	}
	// The messages: the screen player's units captured or destroyed, or
	// those its own captured.
	const auto message = [&](uint32_t key, uint32_t hidden) {
		method_at(c, depth, civ3_main_screen_map_message, globals::main_screen, {u32(x), u32(y), key, hidden});
	};
	const auto type_name = [&](int32_t type) { text_param(c, depth, 0, type_of(c, type).name().addr); };
	if (player == screen_player(c)) {
		if (captured != -1) {
			if (several_captured) {
				message(globals::str_units_captured, !screen_sees(c, depth, x, y));
			} else {
				type_name(captured);
				message(globals::str_unit_captured, !screen_sees(c, depth, x, y));
			}
		} else if (destroyed != -1) {
			if (several_destroyed) {
				message(globals::str_units_destroyed, !screen_sees(c, depth, x, y));
			} else {
				type_name(destroyed);
				message(globals::str_unit_destroyed, !screen_sees(c, depth, x, y));
			}
		}
	} else if (u.owner() == screen_player(c) && captured != -1) {
		if (several_captured) {
			message(globals::str_their_units_captured, 0);
		} else {
			type_name(captured);
			message(globals::str_their_unit_captured, 0);
		}
	}
	return nothing_captured;
}

} // namespace civ3::units

CIV3_ADAPTER(player_hut_kind, civ3::players::hut_kind);
CIV3_ADAPTER(player_hut_unit_type, civ3::players::hut_unit_type);
CIV3_ADAPTER(player_tech_depth, civ3::players::tech_chain_depth);
CIV3_ADAPTER(player_hut_outcome, civ3::players::hut_outcome);
CIV3_ADAPTER(player_take_goody_hut, civ3::players::take_goody_hut);
CIV3_ADAPTER(player_capture_camp, civ3::players::capture_camp);
CIV3_ADAPTER(player_spawn_at_capital, civ3::players::spawn_at_capital);
CIV3_ADAPTER(unit_can_pillage, civ3::units::can_pillage);
CIV3_ADAPTER(unit_destroy_tile_improvements, civ3::units::destroy_tile_improvements);
CIV3_ADAPTER(unit_capture_units, civ3::units::capture_units);
CIV3_ADAPTER(unit_attack_tile, civ3::units::attack_tile);
