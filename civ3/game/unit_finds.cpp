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

#include "civ3/game/unit_state.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/game/audio.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/game/replay.h"
#include "civ3/game/city.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/ai.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/map_slots.h"
#include "civ3/game/native/audio_policy.h"
#include "civ3/game/native/count_bits.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/scenario.h"
#include "civ3/game/source_literals.h"
#include "civ3/guest/override.h"
#include "platform/timer.h"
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
#include "civ3/net/senders.h"

#include <optional>

namespace {
namespace source_literals {

CIV3_LITERAL(hut_odds, int32_t[63], {
	2, 2, 2, 1, 1, 1, 0, 0, 0,
	9, 8, 7, 5, 4, 3, 1, 0, 0,
	12, 11, 9, 7, 6, 4, 2, 1, 0,
	15, 14, 11, 9, 8, 5, 3, 1, 0,
	17, 16, 13, 11, 10, 6, 4, 2, 1,
	19, 18, 15, 13, 12, 7, 5, 3, 2,
	3, 7, 7, 7, 7, 7, 7, 7, 7,
});

CIV3_STRING(str_bomb_succeeded, "BOMBSUCCEEDED");
CIV3_STRING(str_bombard_succeeded, "BOMBARDSUCCEEDED");
CIV3_STRING(str_capture_barbarian, "CAPTURE_BARBARIAN");
CIV3_STRING(str_have_arty_destroyed, "HAVEARTYDESTROYED");
CIV3_STRING(str_have_destroyed, "HAVEDESTROYED");
CIV3_STRING(str_their_bomb_succeeded, "THEIRBOMBSUCCEEDED");
CIV3_STRING(str_their_bombard_succeeded, "THEIRBOMBARDSUCCEEDED");
CIV3_STRING(str_their_unit_captured, "THEIRUNITCAPTURED");
CIV3_STRING(str_their_units_captured, "THEIRUNITSCAPTURED");
CIV3_STRING(str_unit_captured, "UNITCAPTURED");
CIV3_STRING(str_unit_destroyed, "UNITDESTROYED");
CIV3_STRING(str_units_captured, "UNITSCAPTURED");
CIV3_STRING(str_units_destroyed, "UNITSDESTROYED");

} // namespace source_literals
} // namespace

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
constexpr uint32_t none = 0xFFFFFFFFu;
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
// The hut's techs: the eras it gives, the depth of their prerequisites.
constexpr int32_t most_tech_era = 1, most_depth = 4, least_depth = -9999;
// A player's research slot of its AI's liking of a tech (vtable slot 0x54).
// The tile's overlays (Tile::overlays): a goody hut, a camp, what a
// pillage takes and what it takes of the rest, a barricade, a fortress,
// craters; the river's bits (land improvements).
constexpr uint32_t hut_bit = 0x20, camp_bit = 0x80, pillaged = 0xf000001f, pillageable = 0x1000001f, land_improvements = 0xf,
                   barricade_bit = 0x10000000, fortress_bit = 0x10, railroad_bit = 2, craters_bit = 0x100;
// The game's flags of the flag games (Game::flags): capture the flag,
// return it.
constexpr uint32_t capture_the_flag = 0x4000, return_the_flag = 0x20000;
// The animations of a capture and of a death (Animation::Kind), and the
// game's preference bit of watching them.
constexpr uint32_t kind_captured = 10, kind_death = 6, watch_captures = 0x400;
// The replay's kind of a flag's return.
constexpr uint32_t replay_flag = 10;
constexpr uint32_t has_attacked = 4;
// The air class, whose bombards are bombings.
constexpr int32_t air = 2;
// The kinds of aggression a pillage counts against a tile's owner.
constexpr uint32_t aggression_pillage = 1;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

Player player_of(int32_t p) { return civ3::player(u32(p)); }
int32_t screen_player() { return civ3::the_main_screen().screen_player(); }
bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }
UnitType type_of(int32_t t) { return civ3::the_scenario().unit_types()[u32(t)]; }
Tech tech_of(int32_t t) { return civ3::the_scenario().techs()[u32(t)]; }
Civilization civ_of(int32_t race) {
	return civ3::the_scenario().civilizations()[u32(race)];
}

Unit unit_by_id(int32_t id) { return civ3::find_unit(civ3::the_unit_list(), id); }
bool in_bounds(int32_t x, int32_t y) {
	return civ3::map::in_bounds(civ3::the_map(), x, y);
}
bool type_has(int32_t type, int32_t ability) {
	return civ3::biq::unit_type::has_ability(type_of(type), ability);
}
// What the original inlines of has_ability: the unit's type's ability, or
// that of its army's units.
bool type_or_army_has(const Unit& u, int32_t ability) {
	const int32_t of_army = civ3::units::army_type(u);
	if (type_has(u.type(), ability)) return true;
	return of_army != -1 && type_has(of_army, ability);
}

// The tile's index, as the original inlines tile_at's: unchecked.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(int32_t x, int32_t y) {
	const Map map = civ3::the_map();
	return civ3::map::tile(map, tile_index(map, x, y));
}
bool on_map(const Map& m, int32_t x, int32_t y) { return x >= 0 && x < m.width() && y >= 0 && y < m.height(); }

void text_param(uint32_t index, civ3::gaddr<char> text) {
	civ3::engine::text_param_string(index, text, static_cast<int32_t>(none), static_cast<int32_t>(none));
}
void sound(const Player& p, uint32_t effect) {
	if (screen_player() == p.id()) civ3::game::play_sound_effect(effect);
}
bool on_screen(int32_t x, int32_t y) {
	return civ3::ui::main_screen_tile_on_screen(civ3::the_main_screen(), x, y, 0, 0) != 0;
}
// Whether the screen player has explored the tile at (x, y) by its index.
bool screen_explored(int32_t x, int32_t y) {
	const int32_t id = civ3::player(screen_player()).id();
	return (tile_there(x, y).explored() & bit(id)) != 0;
}
// Whether the screen player sees (x, y): the first of the tile's bits by
// its index, the others by tile_at.
bool screen_sees(int32_t x, int32_t y) {
	const int32_t id = civ3::player(screen_player()).id();
	const uint32_t first = tile_there(x, y).visible()[0];
	const Tile t = civ3::map::tile_at(x, y);
	return ((first | t.visible()[1] | t.visible()[2] | t.visible_by_recon()) & bit(id)) != 0;
}

void set_gold(const Player& p, int32_t total) {
	civ3::players::split_treasury(p.gold_key(), p.gold_rest(), total);
}

int32_t draw(uint32_t limit) {
	return civ3::random::draw(civ3::the_game().random(), limit) & 0xffff;
}
bool has_trait(const Player& p, uint32_t trait) {
	return static_cast<uint8_t>(civ_of(p.race()).has_trait(trait)) != 0;
}

// The tribe a hut's message names: the first not in use of the 15 of the
// player's civilization's culture group, from one drawn, or none.
int32_t hut_tribe(const Player& p) {
	const int32_t from = draw(tribes_per_group);
	const int32_t base = civ_of(p.race()).culture_group() * int32_t{tribes_per_group};
	for (int32_t k = 0; k < int32_t{tribes_per_group}; ++k) {
		const int32_t tribe = plus(base, (k + from) % int32_t{tribes_per_group});
		if (!civ3::the_game().barbarian_tribes_in_use()[u32(tribe)]) return tribe == -1 ? no_tribe : tribe;
	}
	return no_tribe;
}

// The quotient of the game's cities by the other players in it, which a
// game of one player divides by none.
int32_t cities_each() {
	const Game game = civ3::the_game();
	const int32_t total = game.city_count();
	const int32_t players = civ3::game::count_bits(game.player_bits());
	if (players == 1 || (total == INT32_MIN && players == 0)) civ3::divide_error("player_hut_outcome");
	return total / (players - 1);
}

} // namespace

namespace civ3::players {

int32_t hut_kind(Player p) {
	static constexpr uint32_t levels = 9;
	const int32_t r = draw(kind_draw);
	const int32_t level = plus(p.difficulty(), has_trait(p, trait_2) ? 0 : 1);
	if (level < 0 || level >= int32_t{levels}) return nothing;
	const auto odds = [&](uint32_t table) {
		return ::source_literals::hut_odds.get()[table * levels + u32(level)];
	};
	if (!(the_game().flags() & no_hut_cities) && r < odds(0)) return city;
	if (r < odds(1)) return tech;
	if (r < odds(2)) return gold;
	if (r < odds(3)) return settler;
	if (r < odds(4)) return map_around;
	if (r < odds(5)) return unit;
	return odds(6);
}

// The offsets are locals near the top of the frame (the original's are 4
// lower).
void hut_outcome(Player p, int32_t x, int32_t y, int32_t kind, gaddr<uint8_t> done, Unit u) {
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	const Map map = the_map();
	const auto again = [&] { kind = civ3::players::hut_kind(p); };
	// List initialization takes the player's id before the tribe draw.
	struct Message {
		MainScreen screen;
		int32_t player;
		int32_t tribe;
		int32_t outcome;
		std::optional<civ3::Word> value{};
	};
	const auto message = [&](const Message& m) {
		if (m.value)
			ui::main_screen_hut_message(m.screen, m.player, x, y, m.tribe, m.outcome, *m.value, 0);
		else
			ui::main_screen_hut_message(m.screen, m.player, x, y, m.tribe, m.outcome, 0, 0);
		civ3::deref(done) = 1;
	};
	const int32_t landmass = static_cast<int16_t>(tile_there(x, y).get_landmass());
	tile_there(x, y).is_water();
	civ3::map::nearest_city(x, y, p.id(), landmass, static_cast<int32_t>(none), static_cast<int32_t>(none), civ3::City(0));
	if (the_game().flags() & no_hut_cities && kind == city) again();
	const uint32_t at = u32(x), up = u32(y);
	while (!civ3::deref(done).get()) {
		switch (kind) {
		case gold: {
			if (static_cast<int32_t>(tile_there(x, y).get_resource()) != -1) {
				again();
				break;
			}
			const int32_t amount = the_game().turn() >= late_turn ? late_gold : early_gold;
			set_gold(p, plus(plus(p.gold_rest(), amount), p.gold_key()));
			const int32_t resource = civ3::the_scenario().rules().default_money_resource();
			if (resource != -1) {
				tile_there(x, y).set_resource(resource);
				const int32_t r = civ3::the_scenario().rules().default_money_resource();
				const uint32_t count = static_cast<uint32_t>(civ3::map::resource_count(map, r));
				civ3::map::set_resource_count(map, r, static_cast<int32_t>(count + 1));
			}
			sound(p, sound_gold);
			message({the_main_screen(), p.id(), hut_tribe(p), gold, u32(amount)});
			break;
		}
		case map_around: {
			for (int32_t k = 1; k < map_tiles; ++k) {
				map::neighbor_offset(k, dx.ptr(), dy.ptr());
				const int32_t nx = map::wrap_x(map, plus(dx.get(), x));
				const int32_t ny = map::wrap_y(map, plus(dy.get(), y));
				if (!on_map(map, nx, ny)) continue;
				if (static_cast<int16_t>(tile_there(nx, ny).get_landmass()) != landmass &&
				    static_cast<int32_t>(tile_there(nx, ny).terrain_type()) != coast)
					continue;
				if (draw(map_draw)) reveal_tile(p, nx, ny);
			}
			civ3::the_animator().sight_redraw() = 1;
			sound(p, sound_hut);
			message({the_main_screen(), p.id(), hut_tribe(p), map_around});
			break;
		}
		case city: {
			if (!has_trait(p, trait_2) || p.city_count() > cities_each() ||
			    civ3::map::nearest_city_distance() < city_unknown_least || p.city_count() == 0 ||
			    !static_cast<uint32_t>(civ3::ai::city_site_value(civ3::the_game(), static_cast<int32_t>(at), static_cast<int32_t>(up), p.id(), false, nullptr)) ||
			    the_game().flags() & no_hut_cities) {
				again();
				break;
			}
			const City made = create_city(p, x, y, -1, -1, gaddr<const char>(nullptr), true);
			if (multiplayer()) {
				net::send_city(the_mp_object(), made.id(), 0);
				if (int32_t{made.owner()} == screen_player()) {
					net::send_city_owner(the_mp_object(), made.id(), screen_player());
					net::send_city_name(the_mp_object(), made, made.name().ptr());
				}
			}
			if (!made) {
				again();
				break;
			}
			if (the_game().turn() > late_turn)
				civ3::cities::add_population(made, draw(people_draw), static_cast<int32_t>(none));
			if (on_screen(x, y) && screen_explored(x, y))
				civ3::ui::main_screen_draw_tile(civ3::the_main_screen(), static_cast<int32_t>(at), static_cast<int32_t>(up), 3, 0);
			sound(p, sound_hut);
			message({the_main_screen(), p.id(), hut_tribe(p), city});
			break;
		}
		case nothing:
			message({the_main_screen(), p.id(), hut_tribe(p), nothing});
			break;
		case settler: {
			if (plus(p.units_in_production()[13], p.units_by_strategy()[13]) > 0 || p.city_count() > cities_each()) {
				again();
				break;
			}
			const auto made = civ3::players::spawn_unit(p, civ3::the_scenario().rules().start_unit_1(), static_cast<int32_t>(at), static_cast<int32_t>(up), static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
			if (!made) {
				again();
				break;
			}
			sound(p, sound_hut);
			const int32_t type = civ3::the_scenario().rules().start_unit_1();
			const int32_t tribe = hut_tribe(p);
			message({the_main_screen(), p.id(), tribe, settler, type_of(type).name().ptr()});
			break;
		}
		case unit: {
			const int32_t type = hut_unit_type(p, static_cast<int32_t>(at), static_cast<int32_t>(up));
			if (type == civ3::the_scenario().unit_type_count()) {
				again();
				break;
			}
			const Unit made = civ3::players::spawn_unit(p, type, static_cast<int32_t>(at), static_cast<int32_t>(up), static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
			if (!made) {
				again();
				break;
			}
			made.experience() = 0;
			sound(p, sound_hut);
			message({the_main_screen(), p.id(), hut_tribe(p), unit, type_of(type).name().ptr()});
			break;
		}
		case tech: {
			if (p.era() > 0) {
				again();
				break;
			}
			int32_t best = -1, researching = -1, best_score = INT32_MAX;
			const auto count = [&] { return civ3::the_scenario().tech_count().get(); };
			for (int32_t t = 0; t < count(); ++t) {
				if (t == -1 || t == count()) continue;
				const uint32_t known = static_cast<uint32_t>(the_game().per_tech_1()[u32(t)].get());
				if (known & bit(p.id()) || t >= count()) continue;
				const int32_t era = tech_of(t).era();
				if (era > p.era() || era == -1) continue;
				bool ready = true;
				for (uint32_t k = 0; k < 4 && ready; ++k)
					ready = has_tech(p, tech_of(t).prerequisites()[k]);
				if (!ready || tech_of(t).era() > most_tech_era) continue;
				multiplayer();
				if (p.research() == t) {
					researching = t;
					continue;
				}
				if (t >= 0 && t < count()) {
					int32_t deepest = least_depth;
					for (uint32_t k = 0; k < 4; ++k) {
						const int32_t d = tech_chain_depth(p, tech_of(t).prerequisites()[k], 1);
						if (d > deepest) deepest = d;
					}
					if (deepest > most_depth) continue;
				}
				const int32_t chance = draw(tech_draw);
				const int32_t score = plus(p.tech_value(t, false, false), chance);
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
			sound(p, sound_hut);
			const int32_t tribe = hut_tribe(p);
			civ3::ui::main_screen_hut_message(civ3::the_main_screen(), p.id(), static_cast<int32_t>(at), static_cast<int32_t>(up), tribe, static_cast<int32_t>(tech), tech_of(best).name().ptr(), best);
			if (multiplayer())
				net::unlock_technology(the_mp_object(), p.id(), best, 0, 1, 1);
			else
				players::unlock_technology(p, best, 0, 1, 1);
			civ3::deref(done) = 1;
			break;
		}
		case barbarians: {
			if (has_trait(p, trait_2) || civ3::map::nearest_city_steps() < barbarian_city_distance ||
			    p.city_count() == 0 || p.military_unit_count() == 0 || (u && units::has_ability(u, UnitType::all_terrain_as_roads))) {
				again();
				break;
			}
			const int32_t tribe = hut_tribe(p);
			int32_t spawned = 0, left = barbarian_units, type = 0;
			for (int32_t k = 1; k < 9; ++k) {
				const int32_t direction = plus(the_game().turn(), k) % 8 + 1;
				map::neighbor_offset(direction, dx.ptr(), dy.ptr());
				const int32_t nx = map::wrap_x(map, plus(x, dx.get()));
				const int32_t ny = map::wrap_y(map, plus(y, dy.get()));
				if (!on_map(map, nx, ny)) continue;
				if (static_cast<uint8_t>(tile_there(nx, ny).is_water())) continue;
				if (map::holder_at(nx, ny, -1, true) != -1) continue;
				if (!draw(u32(left < 1 ? 1 : left))) continue;
				type = civ3::the_scenario().rules().basic_barbarian();
				const Unit made = civ3::players::spawn_unit(civ3::player(0), type, nx, ny, tribe, static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
				if (!made) continue;
				made.experience() = 0;
				spawned += 1;
				left -= 1;
				civ3::ui::main_screen_redraw_explored_tile(civ3::the_main_screen(), nx, ny);
			}
			if (!spawned) {
				again();
				break;
			}
			sound(p, sound_hut);
			message({the_main_screen(), p.id(), tribe, barbarians, type_of(type).name().ptr()});
			break;
		}
		default:
			break;
		}
	}
}

// The flag of the outcome is the x argument's slot.
void take_goody_hut(Player p, int32_t x, int32_t y, Unit u) {
	civ3::storage_t<uint8_t> done_storage = static_cast<uint8_t>(x);
	civ3::Local<uint8_t> done = civ3::local_view<uint8_t>(done_storage);
	if (p.id() == 0) return;
	tile_there(x, y).clear_flags(0, hut_bit, -1, -1);
	if (on_screen(x, y) && screen_explored(x, y))
		civ3::ui::main_screen_redraw_explored_tile(civ3::the_main_screen(), x, y);
	done = 0;
	const int32_t kind = u ? civ3::players::hut_kind(p) : city;
	civ3::players::hut_outcome(p, x, y, kind, done.ptr(), u);
	if (p.id() == screen_player()) civ3::game::advisor_close();
}

void capture_camp(Player p, int32_t x, int32_t y) {
	set_gold(p, plus(plus(p.gold_key(), p.gold_rest()), camp_gold));
	if (screen_player() == p.id()) {
		const int16_t tribe = static_cast<int16_t>(tile_there(x, y).get_barbarian_tribe());
		text_param(0, civ3::the_scenario().civilizations()[0].city_names()[u32(tribe)].text().ptr());
		civ3::ui::main_screen_map_message(civ3::the_main_screen(), x, y, ::source_literals::str_capture_barbarian.ptr(), 0);
		civ3::game::play_sound_effect(sound_gold);
	}
	tile_there(x, y).clear_flags(0, camp_bit, -1, -1);
	const int16_t tribe = static_cast<int16_t>(tile_there(x, y).get_barbarian_tribe());
	civ3::the_game().barbarian_tribes_in_use()[u32(int32_t{tribe})] = 0;
	tile_there(x, y).set_barbarian_tribe(-1);
	if (on_screen(x, y) && screen_explored(x, y)) civ3::the_animator().map_redraw() = 1;
}

void spawn_at_capital(Player p, int32_t type) {
	const Game game = the_game();
	if (!(game.player_bits() & bit(p.id())) || !(game.flags() & flag_games)) return;
	if (p.city_count() <= 0) {
		p.victory_points()[1] += 1;
		return;
	}
	const City capital{civ3::the_city_list().object(p.capital()).as<City>()};
	civ3::players::spawn_unit(p, type, int32_t{capital.x()}, int32_t{capital.y()}, static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
}

// From a random type on (the game's draw of the count), each type in steps
// of 3 (or 1 where 3 divides the count): one not of ability 0 that the
// barbarians and the player's civilization have, of the tile's class (sea
// on water), of the player's era (a type without a tech of the first), and
// that every other player in the game has or can build. The count where
// none is.
int32_t hut_unit_type(Player p, int32_t x, int32_t y) {
	const Map map = the_map();
	const int32_t cls = static_cast<uint8_t>(map::tile(map, static_cast<int32_t>(
		(u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF)).is_water()) ? 1 : 0;
	const auto count = [&] { return civ3::the_scenario().unit_type_count().get(); };
	const int32_t step = count() % 3 != 0 ? 3 : 1;
	int32_t t = random::draw(the_game().random(), u32(count())) & 0xffff;
	for (int32_t k = 0; k < count(); ++k) {
		const auto type = civ3::the_scenario().unit_types()[u32(t)];
		bool fits = !biq::unit_type::has_ability(type, 0) && (type.available_to() & 1) &&
		            (type.available_to() & 1u << (u32(p.race().get()) & 31)) && type.unit_class() == cls;
		if (fits) {
			const int32_t tech = type.required_tech();
			fits = p.era() == (tech == -1 ? 0 : tech_of(tech).era());
		}
		if (fits) {
			int32_t players = 0, have = 0;
			for (uint32_t k2 = 1; k2 < Player::count; ++k2) {
				const Player q = player(k2);
				if (!(the_game().player_bits() & 1u << (u32(q.id().get()) & 31))) continue;
				++players;
				const int16_t n = q.unit_type_counts()[u32(t)];
				if (n > 0) have += n;
				else if (civ3::players::can_build_unit(q, t, 1, false)) ++have;
			}
			if (have >= players && players > 0) return t;
		}
		t = static_cast<int32_t>(u32(t) + u32(step)) % count();
	}
	return count();
}

// `depth` plus the longest chain of prerequisites under a tech: `depth`
// itself for a tech outside the scenario's, such as none (-1).
int32_t tech_chain_depth(Player p, int32_t tech, int32_t depth) {
	if (tech < 0 || tech >= civ3::the_scenario().tech_count()) return depth;
	int32_t deepest = -9999;
	for (uint32_t k = 0; k < 4; ++k) {
		const int32_t d = tech_chain_depth(p, tech_of(tech).prerequisites()[k], plus(depth, 1));
		if (d > deepest) deepest = d;
	}
	return deepest;
}

} // namespace civ3::players

namespace civ3::units {

bool can_pillage(Unit u, int32_t x, int32_t y) {
	if (u.status() & has_attacked && !type_or_army_has(u, UnitType::blitz)) return false;
	if (tile::has_city(tile_there(x, y))) return false;
	if (tile::has_colony(tile_there(x, y))) return false;
	// The buildings alone (airfield, radar tower, outpost) leave nothing to pillage.
	return (tile_there(x, y).get_overlays(0) & pillageable) != 0;
}

void destroy_tile_improvements(Unit u, bool bombard, int32_t x, int32_t y, int32_t player) {
	const auto map_message = [&](gaddr<const char> key) {
		civ3::ui::main_screen_map_message(civ3::the_main_screen(), x, y, key, 1);
	};
	if (bombard && !fighter::bombard_roll(the_fighter(), u, x, y)) {
		bombard_animation(u, x, y, false);
		if (u.owner() != screen_player() && player != screen_player()) return;
		const bool own = u.owner() == screen_player();
		if (type_of(u.type()).unit_class() == air)
			map_message(own ? ::civ3::source_literals::str_bomb_failed.ptr() : ::civ3::source_literals::str_their_bomb_failed.ptr());
		else
			map_message(own ? ::civ3::source_literals::str_bombard_failed.ptr() : ::civ3::source_literals::str_their_bombard_failed.ptr());
		return;
	}
	civ3::players::count_aggression(player_of(u.owner()), player, static_cast<int32_t>(aggression_pillage));
	const Tile t = tile_there(x, y);
	const auto overlays = [&] { return t.get_overlays(0); };
	if (static_cast<uint8_t>(t.has_barricade(0))) {
		// A barricade falls back to a fortress; the rest stays.
		const uint32_t kept = overlays();
		t.clear_flags(0, pillaged, x, y);
		t.set_flags(0, (kept & ~barricade_bit) | fortress_bit, x, y);
	} else if (static_cast<uint8_t>(t.has_railroad(0))) {
		t.clear_flags(0, railroad_bit, x, y);
	} else if (overlays() & land_improvements) {
		t.clear_flags(0, land_improvements, x, y);
	} else {
		if (static_cast<uint8_t>(t.has_airfield(0))) {
			const auto id = static_cast<int16_t>(t.get_building());
			if (const MapBuilding base = civ3::airbases().at_address<MapBuilding>(civ3::airbases().object(id)))
				civ3::buildings::remove_airbase(base, true);
		}
		if (static_cast<uint8_t>(t.has_outpost(0)))
			civ3::map::remove_outpost(civ3::the_map(), x, y);
		if (static_cast<uint8_t>(t.has_radar(0)))
			civ3::map::remove_radar_tower(civ3::the_map(), x, y);
		t.clear_flags(0, pillaged, x, y);
	}
	const int32_t owner_id = civ3::player(u.owner()).id();
	if (tile_there(x, y).explored() & bit(owner_id))
		players::reveal_tile(player_of(u.owner()), x, y);
	bombard_animation(u, x, y, true);
	if ((u.owner() == screen_player() || player == screen_player()) && bombard) {
		const bool own = u.owner() == screen_player();
		if (type_of(u.type()).unit_class() == air)
			map_message(own ? ::source_literals::str_bomb_succeeded.ptr() : ::source_literals::str_their_bomb_succeeded.ptr());
		else
			map_message(own ? ::source_literals::str_bombard_succeeded.ptr() : ::source_literals::str_their_bombard_succeeded.ptr());
	}
	if (player > 0 && player != u.owner() && player == screen_player()) {
		const City near = civ3::map::nearest_city(x, y, static_cast<int32_t>(none), static_cast<int32_t>(none), static_cast<int32_t>(none), screen_player(), civ3::City(0));
		if (near) {
			text_param(0, civ3::players::civ_noun(player_of(u.owner())));
			text_param(1, near.name().ptr());
			text_param(2, civ3::players::civ_adjective(player_of(u.owner())));
			map_message(bombard ? ::source_literals::str_have_arty_destroyed.ptr() : ::source_literals::str_have_destroyed.ptr());
		}
	}
	if (on_screen(x, y) && screen_explored(x, y)) civ3::the_animator().map_redraw() = 1;
	if (bombard && type_of(u.type()).creates_craters() && !(overlays() & pillaged))
		t.set_flags(0, overlays() | craters_bit, x, y);
}

void attack_tile(Unit u, int32_t x, int32_t y, bool bombard) {
	const Tile t = tile_there(x, y);
	if (tile::has_city(t) || tile::has_colony(t)) return;
	const int32_t territory = static_cast<uint8_t>(t.get_territory());
	if (territory > 0) {
		if (!multiplayer() && !confirm_war(u, territory, true)) return;
		if (multiplayer() && (the_game().human_players() & bit(civ3::player(u.owner()).id())))
			players::declare_war(player_of(u.owner()), territory, 0);
		may_declare_war(u, territory, true);
	} else {
		// Outside anyone's territory, each player near the tile counts it.
		for (int32_t p = 1; p < int32_t{Player::count}; ++p) {
			if (!(the_game().player_bits() & bit(civ3::player(p).id())) || p == u.owner()) continue;
			if (civ3::map::territory_near(civ3::the_map(), x, y, p))
				player_of(p).relations()[u32(u.owner())][Player::incidents] += 1;
		}
	}
	const int32_t kind = type_of(u.type()).unit_class();
	if (kind == air && try_flying_over_tile(u, x, y)) return;
	if (kind == air) {
		if (civ3::ui::main_screen_watches_unit_at(civ3::the_main_screen(), x, y, u))
			animate_strike(u, x, y);
	} else {
		const int32_t screen = screen_player();
		const Game game = the_game();
		if (multiplayer()) game.debug_bits() &= ~0x0cu;
		const bool seen = (game.debug_bits() & 8) || players::sees_tile(player_of(screen), u.x(), u.y()) ||
		                  (player_of(screen).contact()[u32(u.owner())] & Player::military_map);
		if (seen && (civ3::game::preferences_for(civ3::the_game(), kind) & watch_captures) &&
		    !multiplayer()) {
			civ3::ui::main_screen_show_tile(civ3::the_main_screen(), x, y);
			u.unknown_1dc() = 1;
			const uint32_t facing = static_cast<uint32_t>(civ3::map::direction(minus(x, u.x()), minus(y, u.y())));
			units::play_attack_animation(u, static_cast<int32_t>(facing));
			u.unknown_1dc() = 0;
		}
	}
	// It spends all its moves on a barricade and a road move's elsewhere; an
	// army spends them only on a barricade.
	const auto barricade = [&] { return static_cast<uint8_t>(t.has_barricade(0)) != 0; };
	if (!type_has(u.type(), UnitType::army) || barricade()) {
		u.status() |= has_attacked;
		if (barricade())
			u.moves_used() = max_move_points(u);
		else
			u.moves_used() = plus(u.moves_used(), civ3::the_scenario().rules().road_movement_rate());
	}
	if (!(t.get_overlays(0) & pillaged)) {
		bombard_animation(u, x, y, false);
		return;
	}
	if (!multiplayer()) {
		destroy_tile_improvements(u, bombard, x, y, territory);
		return;
	}
	if (civ3::net::is_multiplayer_host())
		net::send_pillage(the_mp_object(), u.id(), bombard, x, y, territory);
}

// The walk's next slot is a local of the frame, at 0x20 below the entry
// esp; the calls are below a frame a dword shorter than the original's.
uint8_t capture_units(Unit u, int32_t x, int32_t y, int32_t player) {
	civ3::storage_t<int32_t> next_storage{};
	const civ3::Local<int32_t> next = civ3::local_view<int32_t>(next_storage);
	const Game game = the_game();
	// The player of a race, the whole of eax but in a flag's return, which
	// takes its low byte.
	const auto race_player = [&](int32_t race) {
		const civ3::biq::Civilization civ = civ3::the_scenario().civilizations()[u32(race)];
		return civ3::biq::civilization::player(civ);
	};
	const auto captive_player = [&](const Unit& v) {
		return v.captive_race() == -1 ? -1 : int32_t{static_cast<int8_t>(race_player(v.captive_race()))};
	};
	const auto flag = [&](const Unit& v) { return has_ability(v, UnitType::flag_unit); };
	const auto spawn = [&](int32_t owner, int32_t type, int32_t race) {
		return civ3::players::spawn_unit(player_of(owner), type, x, y, static_cast<int32_t>(none), static_cast<int32_t>(none), 1, 0, race);
	};
	// 0x005b70b3 pushes the race's full player result. The other two
	// paths push the attacker's owner dword (0x005b7154, 0x005b7818).
	const auto replay = [&](int32_t who) {
		civ3::replay::add(civ3::the_replay(), static_cast<uint8_t>(replay_flag), who, u.x(), u.y(), nullptr, 0);
	};
	const auto at_capital = [&](int32_t who, int32_t type) {
		civ3::players::spawn_at_capital(player_of(who), type);
	};
	// The battle's animation of a unit of a kind, where the screen player
	// watches: the network game's queue, or played here with the unit
	// facing the attacker.
	const auto animate = [&](const Unit& v, int32_t kind) {
		if (multiplayer()) {
			mp::queue_animation(v.id(), kind, -1, platform::timer::milliseconds());
			return;
		}
		civ3::ui::main_screen_show_tile(civ3::the_main_screen(), v.x(), v.y());
		civ3::the_animator().animating() = 1;
		v.unknown_1dc() = 1;
		v.animation().direction() = civ3::map::direction(minus(u.x(), v.x()), minus(u.y(), v.y()));
		civ3::ui::animator_play_unit(civ3::the_animator(), v, kind, 0);
		v.unknown_1dc() = 0;
		civ3::the_animator().animating() = 0;
	};
	const auto watched = [&](const Unit& v, bool art) {
		return screen_sees(v.x(), v.y()) &&
		       civ3::game::preferences_for(civ3::the_game(), type_of(u.type()).unit_class()) &
		           watch_captures &&
		       (!art || static_cast<uint8_t>(civ3::engine::unit_type_art_has(civ3::UnitTypeArt(v.animation().info().get().as<civ3::UnitTypeArt>()), kind_captured)));
	};
	const auto walk = [&](auto&& each) {
		if (!in_bounds(x, y)) return;
		const Stack units{next.ptr()};
		for (int32_t id = units.first(map::tile_at(x, y)); id != -1; id = units.after())
			each(id);
	};
	uint8_t nothing_captured = 1;
	Unit dying{0};
	// The flags of a flag game the units of `player` carry go home.
	if (game.flags() & flag_games) {
		walk([&](int32_t id) {
			const Unit v = unit_by_id(id);
			if (!v || v.owner() != player || v.captive_race() == -1) return;
			if (static_cast<uint8_t>(tile_there(x, y).is_water())) {
				const int32_t ux = u.x(), uy = u.y();
				// 0x005b6e33 sign-extends the captive player's byte before the push.
				civ3::replay::add(civ3::the_replay(), static_cast<uint8_t>(replay_flag), captive_player(v), ux, uy, nullptr, 0);
				const int16_t type = v.captive_type();
				at_capital(captive_player(v), type);
			} else {
				const Unit made = civ3::players::spawn_unit(player_of(player), int32_t{v.captive_type()}, u.x(), u.y(), static_cast<int32_t>(none), static_cast<int32_t>(none), 1, 0, static_cast<int32_t>(none));
				if (made) made.race() = v.captive_race();
			}
			v.captive_race() = -1;
			v.captive_type() = -1;
		});
	}
	bool several_captured = false, several_destroyed = false;
	int32_t captured = -1, destroyed = -1;
	walk([&](int32_t id) {
		const Unit v = unit_by_id(id);
		if (!v || v.owner() != player || u.owner() == player) return;
		if (defence_strength(v) != 0 && type_of(v.type()).unit_class() != air) return;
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
			const bool water = static_cast<uint8_t>(tile_there(x, y).is_water());
			if (water && type_of(v.type()).unit_class() != UnitType::sea) {
				if (!(game.flags() & flag_games) || !flag(v)) return;
				replay(race_player(v.race()));
				at_capital(race_player(v.race()), v.type());
				return;
			}
			if (game.flags() & capture_the_flag && flag(v)) {
				if (v.race() == civ3::player(u.owner()).race() &&
				    !civ3::the_scenario().game_setup().capture_any_flag()) {
					replay(u.owner());
					at_capital(u.owner(), v.type());
					return;
				}
				capture(true);
				return;
			}
			if (game.flags() & return_the_flag && flag(v)) {
				if (!civ3::the_scenario().game_setup().capture_any_flag()) {
					const biq::GameSetup setup = civ3::the_scenario().game_setup();
					const auto alliance = [&](int32_t p) {
						return biq::game_setup::civ_alliance(setup, civ3::player(p).race());
					};
					bool same;
					if (!alliance(v.owner())) {
						same = civ3::player(v.owner()).race() ==
						       civ3::player(u.owner()).race();
					} else {
						const int32_t theirs = civ3::player(v.owner()).race();
						const int32_t ours = alliance(u.owner());
						same = biq::game_setup::civ_alliance(setup, theirs) == ours;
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
			if (defence_strength(v) != 0) return;
			if (type_of(v.type()).population_cost() > 0) {
				nothing_captured = 0;
				if (watched(v, false)) animate(v, kind_captured);
				for (int32_t k = 0; k < type_of(v.type()).population_cost(); ++k) {
					count_captured(v.type());
					spawn(u.owner(), civ3::the_scenario().rules().captured_unit(), v.race());
				}
				return;
			}
			if (!civ3::players::can_build_unit(player_of(u.owner()), v.type(), 1, false))
				return;
			if (type_or_army_has(v, UnitType::nuclear) || type_has(v.type(), UnitType::army) ||
			    has_ability(v, UnitType::great_leader))
				return;
			capture(true);
		}();
		// What follows each: a flag of the barbarians' back at its
		// civilization's capital, the count of what was destroyed, its
		// death's animation and the unit's end.
		if (u.owner() == 0 && game.flags() & flag_games && flag(v) &&
		    civ3::the_scenario().game_setup().respawn_flag_units() == 1)
			at_capital(race_player(v.race()), v.type());
		if (destroyed == -1) {
			if (!(game.flags() & flag_games) || !flag(v)) destroyed = v.type();
		} else {
			several_destroyed = true;
		}
		const bool shown = screen_sees(v.x(), v.y()) && captured == -1 &&
		                   !type_or_army_has(v, UnitType::nuclear) &&
		                   !type_or_army_has(v, UnitType::tactical_missile) &&
		                   civ3::game::preferences_for(civ3::the_game(), type_of(u.type()).unit_class()) & watch_captures;
		if (multiplayer()) {
			if (dying) mp::queue_animation(dying.id(), kind_death, u.owner(), platform::timer::milliseconds());
			dying = v;
		} else if (shown) {
			civ3::ui::main_screen_show_tile(civ3::the_main_screen(), v.x(), v.y());
			civ3::the_animator().animating() = 1;
			v.unknown_1dc() = 1;
			v.animation().direction() = civ3::map::direction(minus(u.x(), v.x()), minus(u.y(), v.y()));
			civ3::ui::animator_play_unit(civ3::the_animator(), v, static_cast<int32_t>(kind_death), 0);
			v.unknown_1dc() = 0;
			civ3::the_animator().animating() = 0;
		}
		civ3::players::count_aggression(player_of(u.owner()), v.owner(), 1);
		if (!multiplayer()) civ3::units::despawn(v, u.owner(), false, false, false, false, false, false);
	});
	if (multiplayer()) {
		if (dying) {
			const uint32_t now = platform::timer::milliseconds();
			const auto facing = static_cast<uint32_t>(civ3::map::direction(minus(dying.x(), u.x()), minus(dying.y(), u.y())));
			mp::queue_animation(dying.id(), kind_death, u.owner(), now, 2, u32(u.id()), facing);
			nothing_captured = 0;
		} else if (civ3::net::is_multiplayer_host()) {
			const City city = map::city_at(x, y);
			if (city) {
				if (const City listed{civ3::the_city_list().object(city.id()).as<City>()})
					civ3::captured_city_flags()[u32(listed.id())] = 0;
			}
			const uint32_t facing = static_cast<uint32_t>(civ3::map::direction(minus(x, u.x()), minus(y, u.y())));
			net::send_capture(the_mp_object(), u, facing);
			nothing_captured = 0;
		}
	}
	// The messages: the screen player's units captured or destroyed, or
	// those its own captured.
	const auto message = [&](gaddr<const char> key, uint32_t hidden) {
		civ3::ui::main_screen_map_message(civ3::the_main_screen(), x, y, key, static_cast<int32_t>(hidden));
	};
	const auto type_name = [&](int32_t type) { text_param(0, type_of(type).name().ptr()); };
	if (player == screen_player()) {
		if (captured != -1) {
			if (several_captured) {
				message(::source_literals::str_units_captured.ptr(), !screen_sees(x, y));
			} else {
				type_name(captured);
				message(::source_literals::str_unit_captured.ptr(), !screen_sees(x, y));
			}
		} else if (destroyed != -1) {
			if (several_destroyed) {
				message(::source_literals::str_units_destroyed.ptr(), !screen_sees(x, y));
			} else {
				type_name(destroyed);
				message(::source_literals::str_unit_destroyed.ptr(), !screen_sees(x, y));
			}
		}
	} else if (u.owner() == screen_player() && captured != -1) {
		if (several_captured) {
			message(::source_literals::str_their_units_captured.ptr(), 0);
		} else {
			type_name(captured);
			message(::source_literals::str_their_unit_captured.ptr(), 0);
		}
	}
	return nothing_captured;
}

} // namespace civ3::units

