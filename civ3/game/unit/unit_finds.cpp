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
#include "civ3/game/interface.h"
#include "civ3/net/state.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/snippets.h"
#include "civ3/game/audio.h"
#include "civ3/globals.h"
#include "civ3/game/replay.h"
#include "civ3/game/city.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/ai.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/map_slots.h"
#include "civ3/game/clamp.h"
#include "civ3/game/scenario.h"
#include "civ3/game/source_literals.h"
#include "civ3/exe_names.h"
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
#include "civ3/game/state.h"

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
using civ3::Game;
using civ3::IdList;
using civ3::Map;
using civ3::MapBuilding;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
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

Tech* tech_of(civ3::GameState& rules_state, int32_t t) { return &rules_state.scenario.techs[t]; }
Civilization* civ_of(civ3::GameState& rules_state, int32_t race) {
	return &rules_state.scenario.civilizations[race];
}

bool type_has(civ3::GameState& rules_state, int32_t type, int32_t ability) {
	return civ3::scenario::unit_type(rules_state, type)->has_ability(ability);
}
// What the original inlines of has_ability: the unit's type's ability, or
// that of its army's units.
bool type_or_army_has(civ3::GameState& rules_state, Unit* u, int32_t ability) {
	const int32_t of_army = u->army_type(rules_state);
	if (type_has(rules_state, u->type, ability)) return true;
	return of_army != -1 && type_has(rules_state, of_army, ability);
}

// The tile's index, as the original inlines tile_at's: unchecked.

void text_param(uint32_t index, char* text) {
	civ3::engine::text_param_string(index, text, static_cast<int32_t>(none), static_cast<int32_t>(none));
}
void sound(civ3::GameState& rules_state, Player* p, uint32_t effect) {
	if (civ3::game::the_interface().screen_player() == p->id) civ3::game::play_sound_effect(rules_state, effect);
}
bool on_screen(int32_t x, int32_t y) {
	return civ3::game::the_interface().tile_on_screen(x, y, 0, 0) != 0;
}
// Whether the screen player has explored the tile at (x, y) by its index.
bool screen_explored(civ3::GameState& rules_state, int32_t x, int32_t y) {
	const int32_t id = civ3::player(rules_state, civ3::game::the_interface().screen_player())->id;
	return (civ3::map::tile_at(rules_state, x, y)->explored & civ3::bit(id)) != 0;
}
// Whether the screen player sees (x, y): the first of the tile's bits by
// its index, the others by tile_at.
bool screen_sees(civ3::GameState& rules_state, int32_t x, int32_t y) {
	const int32_t id = civ3::player(rules_state, civ3::game::the_interface().screen_player())->id;
	const uint32_t first = civ3::map::tile_at(rules_state, x, y)->visible[0];
	Tile* t = civ3::map::tile_at(rules_state, x, y);
	return ((first | t->visible[1] | t->visible[2] | t->visible_by_recon) & civ3::bit(id)) != 0;
}

int32_t draw(civ3::GameState& rules_state, uint32_t limit) {
	return rules_state.game.random.draw(limit) & 0xffff;
}
bool has_trait(civ3::GameState& rules_state, Player* p, uint32_t trait) {
	return static_cast<uint8_t>(civ_of(rules_state, p->race)->has_trait(trait)) != 0;
}

// The tribe a hut's message names: the first not in use of the 15 of the
// player's civilization's culture group, from one drawn, or none.
int32_t hut_tribe(civ3::GameState& rules_state, Player* p) {
	const int32_t from = draw(rules_state, tribes_per_group);
	const int32_t base = civ_of(rules_state, p->race)->culture_group * int32_t{tribes_per_group};
	for (int32_t k = 0; k < int32_t{tribes_per_group}; ++k) {
		const int32_t tribe = base + (k + from) % int32_t{tribes_per_group};
		if (!rules_state.game.barbarian_tribes_in_use[tribe]) return tribe == -1 ? no_tribe : tribe;
	}
	return no_tribe;
}

// The quotient of the game's cities by the other players in it, which a
// game of one player divides by none.
int32_t cities_each(civ3::GameState& rules_state) {
	Game* game = &rules_state.game;
	const int32_t total = game->city_count;
	const int32_t players = civ3::game::count_bits(game->player_bits);
	if (players == 1 || (total == INT32_MIN && players == 0)) civ3::divide_error("Player::hut_outcome");
	return total / (players - 1);
}

} // namespace

int32_t civ3::Player::hut_kind(civ3::GameState& rules_state) {
	Player* p = this;
	static constexpr uint32_t levels = 9;
	const int32_t r = draw(rules_state, kind_draw);
	const int32_t level = p->difficulty + (has_trait(rules_state, p, trait_2) ? 0 : 1);
	if (level < 0 || level >= int32_t{levels}) return nothing;
	const auto odds = [&](uint32_t table) {
		return ::source_literals::hut_odds.get()[table * levels + static_cast<uint32_t>(level)];
	};
	if (!(rules_state.game.flags & no_hut_cities) && r < odds(0)) return city;
	if (r < odds(1)) return tech;
	if (r < odds(2)) return gold;
	if (r < odds(3)) return settler;
	if (r < odds(4)) return map_around;
	if (r < odds(5)) return unit;
	return odds(6);
}

// The offsets are locals near the top of the frame (the original's are 4
// lower).
void civ3::Player::hut_outcome(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t kind, uint8_t* done, Unit* u) {
	Player* p = this;
	int32_t dx{};
	int32_t dy{};
	Map* map = &rules_state.scenario.map;
	const auto again = [&] { kind = p->hut_kind(rules_state); };
	// List initialization takes the player's id before the tribe draw.
	struct Message {
		int32_t player;
		int32_t tribe;
		int32_t outcome;
		std::optional<civ3::Word> value{};
	};
	const auto message = [&](const Message& m) {
		if (m.value)
			civ3::game::the_interface().hut_message(m.player, x, y, m.tribe, m.outcome, *m.value, 0);
		else
			civ3::game::the_interface().hut_message(m.player, x, y, m.tribe, m.outcome, 0, 0);
		(*done) = 1;
	};
	const int32_t landmass = static_cast<int16_t>(civ3::map::tile_at(rules_state, x, y)->get_landmass());
	civ3::map::tile_at(rules_state, x, y)->is_water();
	civ3::map::nearest_city(rules_state, x, y, p->id, landmass, static_cast<int32_t>(none), static_cast<int32_t>(none), nullptr);
	if (rules_state.game.flags & no_hut_cities && kind == city) again();
	const uint32_t at = static_cast<uint32_t>(x), up = static_cast<uint32_t>(y);
	while (!(*done)) {
		switch (kind) {
		case gold: {
			if (static_cast<int32_t>(civ3::map::tile_at(rules_state, x, y)->get_resource()) != -1) {
				again();
				break;
			}
			const int32_t amount = rules_state.game.turn >= late_turn ? late_gold : early_gold;
			p->set_treasury(p->gold_rest + amount + p->gold_key);
			const int32_t resource = rules_state.scenario.rules.default_money_resource;
			if (resource != -1) {
				civ3::map::tile_at(rules_state, x, y)->set_resource(rules_state, resource);
				const int32_t r = rules_state.scenario.rules.default_money_resource;
				const uint32_t count = static_cast<uint32_t>(map->resource_count(r));
				map->set_resource_count(r, static_cast<int32_t>(count + 1));
			}
			sound(rules_state, p, sound_gold);
			message({p->id, hut_tribe(rules_state, p), gold, static_cast<uint32_t>(amount)});
			break;
		}
		case map_around: {
			for (int32_t k = 1; k < map_tiles; ++k) {
				map::neighbor_offset(k, &dx, &dy);
				const int32_t nx = map->wrap_x(dx + x);
				const int32_t ny = map->wrap_y(dy + y);
				if (!map->in_bounds(nx, ny)) continue;
				if (static_cast<int16_t>(civ3::map::tile_at(rules_state, nx, ny)->get_landmass()) != landmass &&
				    static_cast<int32_t>(civ3::map::tile_at(rules_state, nx, ny)->terrain_type()) != coast)
					continue;
				if (draw(rules_state, map_draw)) p->reveal_tile(rules_state, nx, ny);
			}
			civ3::game::the_interface().redraw_sight();
			sound(rules_state, p, sound_hut);
			message({p->id, hut_tribe(rules_state, p), map_around});
			break;
		}
		case city: {
			if (!has_trait(rules_state, p, trait_2) || p->city_count > cities_each(rules_state) ||
			    rules_state.nearest_city_distance < city_unknown_least || p->city_count == 0 ||
			    !static_cast<uint32_t>(rules_state.game.city_site_value(rules_state, static_cast<int32_t>(at), static_cast<int32_t>(up), p->id, false, nullptr)) ||
			    rules_state.game.flags & no_hut_cities) {
				again();
				break;
			}
			City* made = p->create_city(rules_state, x, y, -1, -1, static_cast<const char*>(nullptr), true);
			if (civ3::net::is_multiplayer()) {
				the_mp_object().MpObject::send_city(made->id, 0);
				if (int32_t{made->owner} == civ3::game::the_interface().screen_player()) {
					the_mp_object().MpObject::send_city_owner(made->id, civ3::game::the_interface().screen_player());
					the_mp_object().MpObject::send_city_name(made, made->name.ptr());
				}
			}
			if (!made) {
				again();
				break;
			}
			if (rules_state.game.turn > late_turn)
				made->add_population(rules_state, draw(rules_state, people_draw), static_cast<int32_t>(none));
			if (on_screen(x, y) && screen_explored(rules_state, x, y))
				// The original's further two arguments, 3 and 0, are unread.
				civ3::game::the_interface().draw_tile(static_cast<int32_t>(at), static_cast<int32_t>(up));
			sound(rules_state, p, sound_hut);
			message({p->id, hut_tribe(rules_state, p), city});
			break;
		}
		case nothing:
			message({p->id, hut_tribe(rules_state, p), nothing});
			break;
		case settler: {
			if (p->units_in_production[13] + p->units_by_strategy[13] > 0 || p->city_count > cities_each(rules_state)) {
				again();
				break;
			}
			const auto made = p->spawn_unit(rules_state, rules_state.scenario.rules.start_unit_1, static_cast<int32_t>(at), static_cast<int32_t>(up), static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
			if (!made) {
				again();
				break;
			}
			sound(rules_state, p, sound_hut);
			const int32_t type = rules_state.scenario.rules.start_unit_1;
			const int32_t tribe = hut_tribe(rules_state, p);
			message({p->id, tribe, settler, civ3::scenario::unit_type(rules_state, type)->name.ptr()});
			break;
		}
		case unit: {
			const int32_t type = p->hut_unit_type(rules_state, static_cast<int32_t>(at), static_cast<int32_t>(up));
			if (type == rules_state.scenario.unit_type_count) {
				again();
				break;
			}
			Unit* made = p->spawn_unit(rules_state, type, static_cast<int32_t>(at), static_cast<int32_t>(up), static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
			if (!made) {
				again();
				break;
			}
			made->experience = 0;
			sound(rules_state, p, sound_hut);
			message({p->id, hut_tribe(rules_state, p), unit, civ3::scenario::unit_type(rules_state, type)->name.ptr()});
			break;
		}
		case tech: {
			if (p->era > 0) {
				again();
				break;
			}
			int32_t best = -1, researching = -1, best_score = INT32_MAX;
			const auto count = [&] { return rules_state.scenario.tech_count; };
			for (int32_t t = 0; t < count(); ++t) {
				if (t == -1 || t == count()) continue;
				const uint32_t known = static_cast<uint32_t>(rules_state.game.per_tech_1[t]);
				if (known & civ3::bit(p->id) || t >= count()) continue;
				const int32_t era = tech_of(rules_state, t)->era;
				if (era > p->era || era == -1) continue;
				bool ready = true;
				for (uint32_t k = 0; k < 4 && ready; ++k)
					ready = p->has_tech(rules_state, tech_of(rules_state, t)->prerequisites[k]);
				if (!ready || tech_of(rules_state, t)->era > most_tech_era) continue;
				civ3::net::is_multiplayer();
				if (p->research == t) {
					researching = t;
					continue;
				}
				if (t >= 0 && t < count()) {
					int32_t deepest = least_depth;
					for (uint32_t k = 0; k < 4; ++k) {
						const int32_t d = p->tech_chain_depth(rules_state, tech_of(rules_state, t)->prerequisites[k], 1);
						if (d > deepest) deepest = d;
					}
					if (deepest > most_depth) continue;
				}
				const int32_t chance = draw(rules_state, tech_draw);
				const int32_t score = p->tech_value(rules_state, t, false, false) + chance;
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
			sound(rules_state, p, sound_hut);
			const int32_t tribe = hut_tribe(rules_state, p);
			civ3::game::the_interface().hut_message(p->id, static_cast<int32_t>(at), static_cast<int32_t>(up), tribe, static_cast<int32_t>(tech), tech_of(rules_state, best)->name.ptr(), best);
			if (civ3::net::is_multiplayer())
				the_mp_object().MpObject::unlock_technology(p->id, best, 0, 1, 1);
			else
				p->unlock_technology(rules_state, best, 0, 1, 1);
			(*done) = 1;
			break;
		}
		case barbarians: {
			if (has_trait(rules_state, p, trait_2) || rules_state.nearest_city_steps < barbarian_city_distance ||
			    p->city_count == 0 || p->military_unit_count == 0 || (u && u->has_ability(rules_state, UnitType::all_terrain_as_roads))) {
				again();
				break;
			}
			const int32_t tribe = hut_tribe(rules_state, p);
			int32_t spawned = 0, left = barbarian_units, type = 0;
			for (int32_t k = 1; k < 9; ++k) {
				const int32_t direction = (rules_state.game.turn + k) % 8 + 1;
				map::neighbor_offset(direction, &dx, &dy);
				const int32_t nx = map->wrap_x(x + dx);
				const int32_t ny = map->wrap_y(y + dy);
				if (!map->in_bounds(nx, ny)) continue;
				if (static_cast<uint8_t>(civ3::map::tile_at(rules_state, nx, ny)->is_water())) continue;
				if (map::holder_at(rules_state, nx, ny, -1, true) != -1) continue;
				if (!draw(rules_state, static_cast<uint32_t>(left < 1 ? 1 : left))) continue;
				type = rules_state.scenario.rules.basic_barbarian;
				Unit* made = civ3::player(rules_state, 0)->spawn_unit(rules_state, type, nx, ny, tribe, static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
				if (!made) continue;
				made->experience = 0;
				spawned += 1;
				left -= 1;
				civ3::game::the_interface().redraw_explored_tile(nx, ny);
			}
			if (!spawned) {
				again();
				break;
			}
			sound(rules_state, p, sound_hut);
			message({p->id, tribe, barbarians, civ3::scenario::unit_type(rules_state, type)->name.ptr()});
			break;
		}
		default:
			break;
		}
	}
}

// The flag of the outcome is the x argument's slot.
void civ3::Player::take_goody_hut(civ3::GameState& rules_state, int32_t x, int32_t y, Unit* u) {
	Player* p = this;
	uint8_t done = static_cast<uint8_t>(x);
	if (p->id == 0) return;
	civ3::map::tile_at(rules_state, x, y)->clear_flags(rules_state, 0, hut_bit, -1, -1);
	if (on_screen(x, y) && screen_explored(rules_state, x, y))
		civ3::game::the_interface().redraw_explored_tile(x, y);
	done = 0;
	const int32_t kind = u ? p->hut_kind(rules_state) : city;
	p->hut_outcome(rules_state, x, y, kind, &done, u);
	if (p->id == civ3::game::the_interface().screen_player()) civ3::game::map_music_next_track(rules_state);
}

void civ3::Player::capture_camp(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Player* p = this;
	p->set_treasury(p->gold_key + p->gold_rest + camp_gold);
	if (civ3::game::the_interface().screen_player() == p->id) {
		const int16_t tribe = static_cast<int16_t>(civ3::map::tile_at(rules_state, x, y)->get_barbarian_tribe());
		text_param(0, rules_state.scenario.civilizations[0].city_names[tribe].text.ptr());
		civ3::game::the_interface().map_message(x, y, ::source_literals::str_capture_barbarian.ptr(), 0);
		civ3::game::play_sound_effect(rules_state, sound_gold);
	}
	civ3::map::tile_at(rules_state, x, y)->clear_flags(rules_state, 0, camp_bit, -1, -1);
	const int16_t tribe = static_cast<int16_t>(civ3::map::tile_at(rules_state, x, y)->get_barbarian_tribe());
	rules_state.game.barbarian_tribes_in_use[int32_t{tribe}] = 0;
	civ3::map::tile_at(rules_state, x, y)->set_barbarian_tribe(-1);
	if (on_screen(x, y) && screen_explored(rules_state, x, y)) civ3::game::the_interface().redraw_map();
}

void civ3::Player::spawn_at_capital(civ3::GameState& rules_state, int32_t type) {
	Player* p = this;
	Game* game = &rules_state.game;
	if (!(game->player_bits & civ3::bit(p->id)) || !(game->flags & flag_games)) return;
	if (p->city_count <= 0) {
		p->victory_points[1] += 1;
		return;
	}
	City* capital{static_cast<City*>(rules_state.city_list.object(p->capital))};
	p->spawn_unit(rules_state, type, int32_t{capital->x}, int32_t{capital->y}, static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
}

// From a random type on (the game's draw of the count), each type in steps
// of 3 (or 1 where 3 divides the count): one not of ability 0 that the
// barbarians and the player's civilization have, of the tile's class (sea
// on water), of the player's era (a type without a tech of the first), and
// that every other player in the game has or can build. The count where
// none is.
int32_t civ3::Player::hut_unit_type(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Player* p = this;
	Map* map = &rules_state.scenario.map;
	const int32_t cls = static_cast<uint8_t>(map->tile(rules_state, static_cast<int32_t>(
		(static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF))->is_water()) ? 1 : 0;
	const auto count = [&] { return rules_state.scenario.unit_type_count; };
	const int32_t step = count() % 3 != 0 ? 3 : 1;
	int32_t t = rules_state.game.random.draw(static_cast<uint32_t>(count())) & 0xffff;
	for (int32_t k = 0; k < count(); ++k) {
		auto& type = rules_state.scenario.unit_types[t];
		bool fits = !type.has_ability(0) && (type.available_to & 1) &&
		            (type.available_to & 1u << (static_cast<uint32_t>(p->race) & 31)) && type.unit_class == cls;
		if (fits) {
			const int32_t tech = type.required_tech;
			fits = p->era == (tech == -1 ? 0 : tech_of(rules_state, tech)->era);
		}
		if (fits) {
			int32_t players = 0, have = 0;
			for (uint32_t k2 = 1; k2 < Player::count; ++k2) {
				Player* q = player(rules_state, k2);
				if (!(rules_state.game.player_bits & 1u << (static_cast<uint32_t>(q->id) & 31))) continue;
				++players;
				const int16_t n = q->unit_type_counts[t];
				if (n > 0) have += n;
				else if (q->can_build_unit(rules_state, t, 1, false)) ++have;
			}
			if (have >= players && players > 0) return t;
		}
		t = static_cast<int32_t>(static_cast<uint32_t>(t) + static_cast<uint32_t>(step)) % count();
	}
	return count();
}

// `depth` plus the longest chain of prerequisites under a tech: `depth`
// itself for a tech outside the scenario's, such as none (-1).
int32_t civ3::Player::tech_chain_depth(civ3::GameState& rules_state, int32_t tech, int32_t depth) {
	Player* p = this;
	if (tech < 0 || tech >= rules_state.scenario.tech_count) return depth;
	int32_t deepest = -9999;
	for (uint32_t k = 0; k < 4; ++k) {
		const int32_t d = p->tech_chain_depth(rules_state, tech_of(rules_state, tech)->prerequisites[k], depth + 1);
		if (d > deepest) deepest = d;
	}
	return deepest;
}

bool civ3::Unit::can_pillage(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	if (u->status & has_attacked && !type_or_army_has(rules_state, u, UnitType::blitz)) return false;
	if (civ3::map::tile_at(rules_state, x, y)->has_city()) return false;
	if (civ3::map::tile_at(rules_state, x, y)->has_colony()) return false;
	// The buildings alone (airfield, radar tower, outpost) leave nothing to pillage.
	return (civ3::map::tile_at(rules_state, x, y)->get_overlays(0) & pillageable) != 0;
}

void civ3::Unit::destroy_tile_improvements(civ3::GameState& rules_state, bool bombard, int32_t x, int32_t y, int32_t player) {
	Unit* u = this;
	const auto map_message = [&](const char* key) {
		civ3::game::the_interface().map_message(x, y, key, 1);
	};
	if (bombard && !rules_state.scenario.fighter.bombard_roll(rules_state, u, x, y)) {
		u->bombard_animation(rules_state, x, y, false);
		if (u->owner != civ3::game::the_interface().screen_player() && player != civ3::game::the_interface().screen_player()) return;
		const bool own = u->owner == civ3::game::the_interface().screen_player();
		if (civ3::scenario::unit_type(rules_state, u->type)->unit_class == air)
			map_message(own ? ::civ3::source_literals::str_bomb_failed.ptr() : ::civ3::source_literals::str_their_bomb_failed.ptr());
		else
			map_message(own ? ::civ3::source_literals::str_bombard_failed.ptr() : ::civ3::source_literals::str_their_bombard_failed.ptr());
		return;
	}
	civ3::player(rules_state, u->owner)->count_aggression(rules_state, player, static_cast<int32_t>(aggression_pillage));
	Tile* t = civ3::map::tile_at(rules_state, x, y);
	const auto overlays = [&] { return t->get_overlays(0); };
	if (static_cast<uint8_t>(t->has_barricade(0))) {
		// A barricade falls back to a fortress; the rest stays.
		const uint32_t kept = overlays();
		t->clear_flags(rules_state, 0, pillaged, x, y);
		t->set_flags(rules_state, 0, (kept & ~barricade_bit) | fortress_bit, x, y);
	} else if (static_cast<uint8_t>(t->has_railroad(rules_state, 0))) {
		t->clear_flags(rules_state, 0, railroad_bit, x, y);
	} else if (overlays() & land_improvements) {
		t->clear_flags(rules_state, 0, land_improvements, x, y);
	} else {
		if (static_cast<uint8_t>(t->has_airfield(0))) {
			const auto id = static_cast<int16_t>(t->get_building());
			if (MapBuilding* base = static_cast<MapBuilding*>(rules_state.airbase_list.object(id)))
				base->remove_airbase(rules_state, true);
		}
		if (static_cast<uint8_t>(t->has_outpost(0)))
			rules_state.scenario.map.remove_outpost(rules_state, x, y);
		if (static_cast<uint8_t>(t->has_radar(0)))
			rules_state.scenario.map.remove_radar_tower(rules_state, x, y);
		t->clear_flags(rules_state, 0, pillaged, x, y);
	}
	const int32_t owner_id = civ3::player(rules_state, u->owner)->id;
	if (civ3::map::tile_at(rules_state, x, y)->explored & civ3::bit(owner_id))
		civ3::player(rules_state, u->owner)->reveal_tile(rules_state, x, y);
	u->bombard_animation(rules_state, x, y, true);
	if ((u->owner == civ3::game::the_interface().screen_player() || player == civ3::game::the_interface().screen_player()) && bombard) {
		const bool own = u->owner == civ3::game::the_interface().screen_player();
		if (civ3::scenario::unit_type(rules_state, u->type)->unit_class == air)
			map_message(own ? ::source_literals::str_bomb_succeeded.ptr() : ::source_literals::str_their_bomb_succeeded.ptr());
		else
			map_message(own ? ::source_literals::str_bombard_succeeded.ptr() : ::source_literals::str_their_bombard_succeeded.ptr());
	}
	if (player > 0 && player != u->owner && player == civ3::game::the_interface().screen_player()) {
		City* near = civ3::map::nearest_city(rules_state, x, y, static_cast<int32_t>(none), static_cast<int32_t>(none), static_cast<int32_t>(none), civ3::game::the_interface().screen_player(), nullptr);
		if (near) {
			text_param(0, civ3::player(rules_state, u->owner)->civ_noun(rules_state));
			text_param(1, near->name.ptr());
			text_param(2, civ3::player(rules_state, u->owner)->civ_adjective(rules_state));
			map_message(bombard ? ::source_literals::str_have_arty_destroyed.ptr() : ::source_literals::str_have_destroyed.ptr());
		}
	}
	if (on_screen(x, y) && screen_explored(rules_state, x, y)) civ3::game::the_interface().redraw_map();
	if (bombard && civ3::scenario::unit_type(rules_state, u->type)->creates_craters && !(overlays() & pillaged))
		t->set_flags(rules_state, 0, overlays() | craters_bit, x, y);
}

void civ3::Unit::attack_tile(civ3::GameState& rules_state, int32_t x, int32_t y, bool bombard) {
	Unit* u = this;
	Tile* t = civ3::map::tile_at(rules_state, x, y);
	if (t->has_city() || t->has_colony()) return;
	const int32_t territory = static_cast<uint8_t>(t->get_territory());
	if (territory > 0) {
		if (!civ3::net::is_multiplayer() && !u->confirm_war(rules_state, territory, true)) return;
		if (civ3::net::is_multiplayer() && (rules_state.game.human_players & civ3::bit(civ3::player(rules_state, u->owner)->id)))
			civ3::player(rules_state, u->owner)->declare_war(rules_state, territory, 0);
		u->may_declare_war(rules_state, territory, true);
	} else {
		// Outside anyone's territory, each player near the tile counts it.
		for (int32_t p = 1; p < int32_t{Player::count}; ++p) {
			if (!(rules_state.game.player_bits & civ3::bit(civ3::player(rules_state, p)->id)) || p == u->owner) continue;
			if (rules_state.scenario.map.territory_near(rules_state, x, y, p))
				civ3::player(rules_state, p)->relations[u->owner][Player::incidents] += 1;
		}
	}
	const int32_t kind = civ3::scenario::unit_type(rules_state, u->type)->unit_class;
	if (kind == air && u->try_flying_over_tile(rules_state, x, y)) return;
	if (kind == air) {
		if (civ3::game::the_interface().watches(x, y, u))
			u->animate_strike(rules_state, x, y);
	} else {
		const int32_t screen = civ3::game::the_interface().screen_player();
		Game* game = &rules_state.game;
		if (civ3::net::is_multiplayer()) game->debug_bits &= ~0x0cu;
		const bool seen = (game->debug_bits & 8) || civ3::player(rules_state, screen)->sees_tile(rules_state, u->x, u->y) ||
		                  (civ3::player(rules_state, screen)->contact[u->owner] & Player::military_map);
		if (seen && (rules_state.game.preferences_for(kind) & watch_captures) &&
		    !civ3::net::is_multiplayer()) {
			civ3::game::the_interface().show_tile(x, y);
			u->unknown_1dc = 1;
			const uint32_t facing = static_cast<uint32_t>(civ3::map::direction(rules_state, x - u->x, y - u->y));
			u->play_attack_animation(rules_state, static_cast<int32_t>(facing));
			u->unknown_1dc = 0;
		}
	}
	// It spends all its moves on a barricade and a road move's elsewhere; an
	// army spends them only on a barricade.
	const auto barricade = [&] { return static_cast<uint8_t>(t->has_barricade(0)) != 0; };
	if (!type_has(rules_state, u->type, UnitType::army) || barricade()) {
		u->status |= has_attacked;
		if (barricade())
			u->moves_used = u->max_move_points(rules_state);
		else
			u->moves_used = u->moves_used + rules_state.scenario.rules.road_movement_rate;
	}
	if (!(t->get_overlays(0) & pillaged)) {
		u->bombard_animation(rules_state, x, y, false);
		return;
	}
	if (!civ3::net::is_multiplayer()) {
		u->destroy_tile_improvements(rules_state, bombard, x, y, territory);
		return;
	}
	if (civ3::net::is_multiplayer_host())
		the_mp_object().MpObject::send_pillage(u->id, bombard, x, y, territory);
}

// The walk's next slot is a local of the frame, at 0x20 below the entry
// esp; the calls are below a frame a dword shorter than the original's.
uint8_t civ3::Unit::capture_units(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t player) {
	Unit* u = this;
	int32_t next{};
	Game* game = &rules_state.game;
	// The player of a race, the whole of eax but in a flag's return, which
	// takes its low byte.
	const auto race_player = [&](int32_t race) {
		civ3::biq::Civilization* civ = &rules_state.scenario.civilizations[race];
		return civ->player(rules_state);
	};
	const auto captive_player = [&](Unit* v) {
		return v->captive_race == -1 ? -1 : int32_t{static_cast<int8_t>(race_player(v->captive_race))};
	};
	const auto flag = [&](Unit* v) { return v->has_ability(rules_state, UnitType::flag_unit); };
	const auto spawn = [&](int32_t owner, int32_t type, int32_t race) {
		return civ3::player(rules_state, owner)->spawn_unit(rules_state, type, x, y, static_cast<int32_t>(none), static_cast<int32_t>(none), 1, 0, race);
	};
	// 0x005b70b3 pushes the race's full player result. The other two
	// paths push the attacker's owner dword (0x005b7154, 0x005b7818).
	const auto replay = [&](int32_t who) {
		rules_state.replay.add(rules_state, static_cast<uint8_t>(replay_flag), who, u->x, u->y, nullptr, 0);
	};
	const auto at_capital = [&](int32_t who, int32_t type) {
		civ3::player(rules_state, who)->spawn_at_capital(rules_state, type);
	};
	// The battle's animation of a unit of a kind, where the screen player
	// watches: the network game's queue, or played here with the unit
	// facing the attacker.
	const auto animate = [&](Unit* v, int32_t kind) {
		if (civ3::net::is_multiplayer()) {
			mp::queue_animation(v->id, kind, -1, platform::timer::milliseconds());
			return;
		}
		civ3::game::the_interface().show_tile(v->x, v->y);
		civ3::game::the_interface().set_animating(true);
		v->unknown_1dc = 1;
		v->animation.direction = civ3::map::direction(rules_state, u->x - v->x, u->y - v->y);
		civ3::game::the_interface().play_unit(v, kind, 0);
		v->unknown_1dc = 0;
		civ3::game::the_interface().set_animating(false);
	};
	const auto watched = [&](Unit* v, bool art) {
		return screen_sees(rules_state, v->x, v->y) &&
		       rules_state.game.preferences_for(civ3::scenario::unit_type(rules_state, u->type)->unit_class) &
		           watch_captures &&
		       (!art || static_cast<uint8_t>(static_cast<civ3::UnitTypeArt*>(v->animation.info)->has(kind_captured)));
	};
	const auto walk = [&](auto&& each) {
		if (!rules_state.scenario.map.in_bounds(x, y)) return;
		const Stack units{&next};
		for (int32_t id = units.first(rules_state, map::tile_at(rules_state, x, y)); id != -1; id = units.after(rules_state))
			each(id);
	};
	uint8_t nothing_captured = 1;
	Unit* dying = nullptr;
	// The flags of a flag game the units of `player` carry go home.
	if (game->flags & flag_games) {
		walk([&](int32_t id) {
			Unit* v = civ3::find_unit(rules_state, id);
			if (!v || v->owner != player || v->captive_race == -1) return;
			if (static_cast<uint8_t>(civ3::map::tile_at(rules_state, x, y)->is_water())) {
				const int32_t ux = u->x, uy = u->y;
				// 0x005b6e33 sign-extends the captive player's byte before the push.
				rules_state.replay.add(rules_state, static_cast<uint8_t>(replay_flag), captive_player(v), ux, uy, nullptr, 0);
				const int16_t type = v->captive_type;
				at_capital(captive_player(v), type);
			} else {
				Unit* made = civ3::player(rules_state, player)->spawn_unit(rules_state, int32_t{v->captive_type}, u->x, u->y, static_cast<int32_t>(none), static_cast<int32_t>(none), 1, 0, static_cast<int32_t>(none));
				if (made) made->race = v->captive_race;
			}
			v->captive_race = -1;
			v->captive_type = -1;
		});
	}
	bool several_captured = false, several_destroyed = false;
	int32_t captured = -1, destroyed = -1;
	walk([&](int32_t id) {
		Unit* v = civ3::find_unit(rules_state, id);
		if (!v || v->owner != player || u->owner == player) return;
		if (v->defence_strength(rules_state) != 0 && civ3::scenario::unit_type(rules_state, v->type)->unit_class != air) return;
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
			count_captured(v->type);
			if (watched(v, art)) animate(v, kind_captured);
			spawn(u->owner, v->type, v->race);
		};
		[&] {
			if (u->owner == 0) return;
			const bool water = static_cast<uint8_t>(civ3::map::tile_at(rules_state, x, y)->is_water());
			if (water && civ3::scenario::unit_type(rules_state, v->type)->unit_class != UnitType::sea) {
				if (!(game->flags & flag_games) || !flag(v)) return;
				replay(race_player(v->race));
				at_capital(race_player(v->race), v->type);
				return;
			}
			if (game->flags & capture_the_flag && flag(v)) {
				if (v->race == civ3::player(rules_state, u->owner)->race &&
				    !rules_state.scenario.game_setup.capture_any_flag) {
					replay(u->owner);
					at_capital(u->owner, v->type);
					return;
				}
				capture(true);
				return;
			}
			if (game->flags & return_the_flag && flag(v)) {
				if (!rules_state.scenario.game_setup.capture_any_flag) {
					biq::GameSetup* setup = &rules_state.scenario.game_setup;
					const auto alliance = [&](int32_t p) {
						return setup->civ_alliance(civ3::player(rules_state, p)->race);
					};
					bool same;
					if (!alliance(v->owner)) {
						same = civ3::player(rules_state, v->owner)->race ==
						       civ3::player(rules_state, u->owner)->race;
					} else {
						const int32_t theirs = civ3::player(rules_state, v->owner)->race;
						const int32_t ours = alliance(u->owner);
						same = setup->civ_alliance(theirs) == ours;
					}
					if (!same) {
						replay(u->owner);
						at_capital(v->owner, v->type);
						return;
					}
				}
				capture(true);
				return;
			}
			if (v->defence_strength(rules_state) != 0) return;
			if (civ3::scenario::unit_type(rules_state, v->type)->population_cost > 0) {
				nothing_captured = 0;
				if (watched(v, false)) animate(v, kind_captured);
				for (int32_t k = 0; k < civ3::scenario::unit_type(rules_state, v->type)->population_cost; ++k) {
					count_captured(v->type);
					spawn(u->owner, rules_state.scenario.rules.captured_unit, v->race);
				}
				return;
			}
			if (!civ3::player(rules_state, u->owner)->can_build_unit(rules_state, v->type, 1, false))
				return;
			if (type_or_army_has(rules_state, v, UnitType::nuclear) || type_has(rules_state, v->type, UnitType::army) ||
			    v->has_ability(rules_state, UnitType::great_leader))
				return;
			capture(true);
		}();
		// What follows each: a flag of the barbarians' back at its
		// civilization's capital, the count of what was destroyed, its
		// death's animation and the unit's end.
		if (u->owner == 0 && game->flags & flag_games && flag(v) &&
		    rules_state.scenario.game_setup.respawn_flag_units == 1)
			at_capital(race_player(v->race), v->type);
		if (destroyed == -1) {
			if (!(game->flags & flag_games) || !flag(v)) destroyed = v->type;
		} else {
			several_destroyed = true;
		}
		const bool shown = screen_sees(rules_state, v->x, v->y) && captured == -1 &&
		                   !type_or_army_has(rules_state, v, UnitType::nuclear) &&
		                   !type_or_army_has(rules_state, v, UnitType::tactical_missile) &&
		                   rules_state.game.preferences_for(civ3::scenario::unit_type(rules_state, u->type)->unit_class) & watch_captures;
		if (civ3::net::is_multiplayer()) {
			if (dying) mp::queue_animation(dying->id, kind_death, u->owner, platform::timer::milliseconds());
			dying = v;
		} else if (shown) {
			civ3::game::the_interface().show_tile(v->x, v->y);
			civ3::game::the_interface().set_animating(true);
			v->unknown_1dc = 1;
			v->animation.direction = civ3::map::direction(rules_state, u->x - v->x, u->y - v->y);
			civ3::game::the_interface().play_unit(v, static_cast<int32_t>(kind_death), 0);
			v->unknown_1dc = 0;
			civ3::game::the_interface().set_animating(false);
		}
		civ3::player(rules_state, u->owner)->count_aggression(rules_state, v->owner, 1);
		if (!civ3::net::is_multiplayer()) v->despawn(rules_state, u->owner, false, false, false, false, false, false);
	});
	if (civ3::net::is_multiplayer()) {
		if (dying) {
			const uint32_t now = platform::timer::milliseconds();
			const auto facing = static_cast<uint32_t>(civ3::map::direction(rules_state, dying->x - u->x, dying->y - u->y));
			mp::queue_animation(dying->id, kind_death, u->owner, now, 2, static_cast<uint32_t>(u->id), facing);
			nothing_captured = 0;
		} else if (civ3::net::is_multiplayer_host()) {
			City* city = map::city_at(rules_state, x, y);
			if (city) {
				if (City* listed{static_cast<City*>(rules_state.city_list.object(city->id))})
					mp_city_flags()[listed->id] = 0;
			}
			const uint32_t facing = static_cast<uint32_t>(civ3::map::direction(rules_state, x - u->x, y - u->y));
			the_mp_object().MpObject::send_capture(u, facing);
			nothing_captured = 0;
		}
	}
	// The messages: the screen player's units captured or destroyed, or
	// those its own captured.
	const auto message = [&](const char* key, uint32_t hidden) {
		civ3::game::the_interface().map_message(x, y, key, static_cast<int32_t>(hidden));
	};
	const auto type_name = [&](int32_t type) { text_param(0, civ3::scenario::unit_type(rules_state, type)->name.ptr()); };
	if (player == civ3::game::the_interface().screen_player()) {
		if (captured != -1) {
			if (several_captured) {
				message(::source_literals::str_units_captured.ptr(), !screen_sees(rules_state, x, y));
			} else {
				type_name(captured);
				message(::source_literals::str_unit_captured.ptr(), !screen_sees(rules_state, x, y));
			}
		} else if (destroyed != -1) {
			if (several_destroyed) {
				message(::source_literals::str_units_destroyed.ptr(), !screen_sees(rules_state, x, y));
			} else {
				type_name(destroyed);
				message(::source_literals::str_unit_destroyed.ptr(), !screen_sees(rules_state, x, y));
			}
		}
	} else if (u->owner == civ3::game::the_interface().screen_player() && captured != -1) {
		if (several_captured) {
			message(::source_literals::str_their_units_captured.ptr(), 0);
		} else {
			type_name(captured);
			message(::source_literals::str_their_unit_captured.ptr(), 0);
		}
	}
	return nothing_captured;
}

