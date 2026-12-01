// A tile's yields of food, shields and commerce for a player (the map's
// map_food_yield_at, map_shield_yield_at and map_commerce_yield_at): its
// terrain's, a landmark's own, with its improvements, the resource the player
// sees, a city's tile, the sea, the government's penalty and bonus and the
// civilization's traits; and whether a city's production counts toward a
// mobilized player's shield more.
//
// The yields read the tile through the map's vtable (tile_xy) for what they
// ask of it, and by tile_at's index on the game's map for its terrain and its
// resource, as the original does; `assume_improved` (the AI's view of a
// tile it would improve) counts the irrigation, mine or road it lacks.

#include "civ3/game/scenario.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map_yields.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/exe_names.h"
#include "civ3/game/state.h"

#include <utility>
#include <algorithm>

namespace {

using civ3::City;
using civ3::Map;
using civ3::Tile;
namespace biq = civ3::biq;

// The civilizations' traits that the yields ask: commercial (more commerce
// in a city's tile), industrious (more shields there), agricultural (more
// food in a city's and an irrigated desert's) and seafaring (more commerce
// in a city on a large sea's coast).
constexpr uint32_t commercial = 1, industrious = 5, agricultural = 6, seafaring = 7;
// The flags of the improvements that a sea tile of a city's area counts
// (a harbour's food, an offshore platform's shields, a commercial dock's
// commerce) [guess: which improvements have them].
constexpr uint32_t sea_food = 0x1000000, sea_shields = 0x800000, sea_commerce = 0x2000000;
// The small wonders' flag that adds commerce to every tile of a city's area
// with commerce [guess: Colossus-like].
constexpr uint32_t wonder_commerce = 0x20;
// A sea of more than so many tiles is no lake.
constexpr int32_t lake_tiles = 20;
// The government's penalty takes one from a yield above this.
constexpr int32_t penalty_above = 2;
// A city's production order of a unit (City::OrderType).
constexpr int32_t order_unit = 2;

// The game's map's tile at (x, y) by tile_at's index.
Tile* game_tile(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Map* map = &rules_state.scenario.map;
	const uint32_t index = (static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xffff) >> 1)) & 0xffff;
	return map->tile(rules_state, static_cast<int32_t>(index));
}

// A field of the tile's TERR record, or of its landmark's: is_landmark asked
// first, then the terrain's type.
template <auto plain, auto landmark> int32_t terrain_value(civ3::GameState& rules_state, Tile* t) {
	const bool is_landmark = t->is_landmark();
	const auto type = static_cast<int32_t>(t->terrain_type());
	biq::Terrain* rec = &rules_state.scenario.terrains[type];
	return is_landmark ? rec->*landmark : rec->*plain;
}

bool has_tech(civ3::GameState& rules_state, int32_t player, int32_t tech) {
	return civ3::players::viewer_has_tech(rules_state, player, tech);
}

// The tile's resource where the player knows its tech, else -1.
int32_t resource_seen(civ3::GameState& rules_state, Tile* t, int32_t player) {
	if (t->resource == -1 || !has_tech(rules_state, player, civ3::scenario::resource(rules_state, t->resource)->required_tech)) return -1;
	return t->resource;
}

// The player's civilization's trait, through its record's vtable.
bool trait(civ3::GameState& rules_state, int32_t player, uint32_t which) {
	const int32_t race = civ3::player(rules_state, player)->race;
	biq::Civilization* civ = &rules_state.scenario.civilizations[race];
	return static_cast<uint8_t>(civ->has_trait(static_cast<int32_t>(which))) != 0;
}

biq::Government* government_of(civ3::GameState& rules_state, int32_t player) {
	return &rules_state.scenario.governments[civ3::player(rules_state, player)->government];
}

// The railroad's tech, which an irrigated or mined tile with a railroad
// needs for its yield more.
int32_t railroad_tech(civ3::GameState& rules_state) {
	return rules_state.scenario.worker_jobs[biq::WorkerJob::railroad].required_tech;
}

// A sea tile's landmass, of the game's map's tile there, is a large sea.
bool large_sea(civ3::GameState& rules_state, Map* map, int32_t x, int32_t y) {
	const auto landmass = static_cast<int16_t>(game_tile(rules_state, x, y)->get_landmass());
	return map->continent(landmass)->tile_count > lake_tiles;
}

// The city on the tile at (x, y), by the city list.
City* city_there(civ3::GameState& rules_state, Map* map, int32_t x, int32_t y) {
	return civ3::find_city(&rules_state.city_list, static_cast<int16_t>(map->tile_xy(x, y)->get_city()));
}

// The city's level by its size: 0 a town, 1 a city, 2 a metropolis.
int32_t level_of(civ3::GameState& rules_state, City* city) {
	const int32_t size = city->population.size;
	if (size > rules_state.scenario.rules.city_level_max_size[1]) return 2;
	return size > rules_state.scenario.rules.city_level_max_size[0] ? 1 : 0;
}

bool golden_age(civ3::GameState& rules_state, int32_t player) { return rules_state.game.turn < civ3::player(rules_state, player)->golden_age_end; }

} // namespace

int32_t civ3::Map::food_yield_at(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t, int32_t player, int32_t assume_improved, City* city) {
	Map* map = this;
	if (map->tile_xy(x, y)->has_pollution(0)) return 0;
	Tile* t = game_tile(rules_state, x, y);
	const int32_t resource = resource_seen(rules_state, t, player);
	int32_t food = terrain_value<&biq::Terrain::food, &biq::Terrain::landmark_food>(rules_state, t);
	if (food > 0 && map->tile_xy(x, y)->has_craters(0)) --food;
	if (map->tile_xy(x, y)->has_irrigation(0) || assume_improved) {
		const int32_t bonus = terrain_value<&biq::Terrain::irrigation_bonus,
		                                    &biq::Terrain::landmark_irrigation_bonus>(rules_state, t);
		food = food + bonus;
		if (bonus > 0 && (map->tile_xy(x, y)->has_railroad(rules_state, 0) || assume_improved) &&
		    has_tech(rules_state, player, railroad_tech(rules_state)))
			++food;
		if (static_cast<int32_t>(map->tile_xy(x, y)->terrain_type()) == Tile::desert &&
		    trait(rules_state, player, agricultural))
			++food;
	}
	if (resource != -1) food = food + civ3::scenario::resource(rules_state, resource)->food;
	if (map->tile_xy(x, y)->is_water()) {
		if (!large_sea(rules_state, map, x, y)) ++food;
		else if (city) food = food + city->count_improvements_with_flag(rules_state, sea_food);
	}
	if (map->tile_xy(x, y)->has_city()) {
		// A city's tile gives the food a citizen eats, whatever it had.
		food = rules_state.scenario.rules.food_per_citizen;
		const auto owner = static_cast<int32_t>(map->tile_xy(x, y)->city_owner(rules_state));
		if (trait(rules_state, owner, agricultural)) ++food;
		map->tile_xy(x, y)->get_city();
	}
	if (government_of(rules_state, player)->tile_penalty) {
		// An agricultural civilization's city with fresh water keeps its food.
		const bool spared = trait(rules_state, player, agricultural) && map->tile_xy(x, y)->has_city() &&
		                    static_cast<uint8_t>(map->has_fresh_water(x, y));
		if (!spared && food > penalty_above) return std::max<int32_t>(food - 1, 0);
	}
	return std::max<int32_t>(food, 0);
}

int32_t civ3::Map::shield_yield_at(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t terrain, int32_t player, int32_t assume_improved, City* city) {
	Map* map = this;
	if (map->tile_xy(x, y)->has_pollution(0)) return 0;
	const int32_t resource = resource_seen(rules_state, game_tile(rules_state, x, y), player);
	int32_t shields =
		terrain_value<&biq::Terrain::shields, &biq::Terrain::landmark_shields>(rules_state, game_tile(rules_state, x, y));
	if (shields > 0 && map->tile_xy(x, y)->has_craters(0)) --shields;
	if (map->tile_xy(x, y)->has_mine(0) || assume_improved) {
		const int32_t bonus = terrain_value<&biq::Terrain::mining_bonus,
		                                    &biq::Terrain::landmark_mining_bonus>(rules_state, game_tile(rules_state, x, y));
		shields = shields + bonus;
		if (bonus > 0 && (map->tile_xy(x, y)->has_railroad(rules_state, 0) || assume_improved) &&
		    has_tech(rules_state, player, railroad_tech(rules_state)))
			++shields;
	}
	if (resource != -1) shields = shields + civ3::scenario::resource(rules_state, resource)->shields;
	// Grassland's shield: the terrain the caller gives, and the tile's
	// feature 16.
	if (terrain == Tile::grassland && map->tile_xy(x, y)->has_feature_16()) ++shields;
	if (map->tile_xy(x, y)->is_water() && large_sea(rules_state, map, x, y) && city)
		shields = shields + city->count_improvements_with_flag(rules_state, sea_shields);
	if (City* here = city_there(rules_state, map, x, y)) {
		switch (level_of(rules_state, here)) {
		case 1:
			trait(rules_state, player, industrious);
			++shields;
			break;
		case 2: shields = shields + (trait(rules_state, player, industrious) ? 3 : 2); break;
		default: break;
		}
		if (shields < 1) shields = 1;
	}
	if (golden_age(rules_state, player) && shields > 0) ++shields;
	if (city && shields > 0 && static_cast<uint8_t>(city->builds_for_mobilization(rules_state)) &&
	    city->order.type == order_unit &&
	    rules_state.scenario.unit_types[city->order.id].attack)
		++shields;
	if (government_of(rules_state, player)->tile_penalty && shields > penalty_above) --shields;
	return std::max<int32_t>(shields, 0);
}

int32_t civ3::Map::commerce_yield_at(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t, int32_t player, int32_t assume_improved, City* city) {
	Map* map = this;
	if (map->tile_xy(x, y)->has_pollution(0)) return 0;
	const int32_t resource = resource_seen(rules_state, game_tile(rules_state, x, y), player);
	int32_t commerce = terrain_value<&biq::Terrain::commerce, &biq::Terrain::landmark_commerce>(rules_state, game_tile(rules_state, x, y));
	if (commerce > 0 && map->tile_xy(x, y)->has_craters(0)) --commerce;
	if (map->tile_xy(x, y)->has_road(rules_state, 0) || assume_improved)
		commerce += terrain_value<&biq::Terrain::road_bonus,
		                          &biq::Terrain::landmark_road_bonus>(rules_state, game_tile(rules_state, x, y));
	if (resource != -1) commerce = commerce + civ3::scenario::resource(rules_state, resource)->commerce;
	if (map->tile_xy(x, y)->has_river()) ++commerce;
	if (map->tile_xy(x, y)->is_water() && large_sea(rules_state, map, x, y) && city)
		commerce = commerce + city->count_improvements_with_flag(rules_state, sea_commerce);
	if (City* here = city_there(rules_state, map, x, y)) {
		switch (level_of(rules_state, here)) {
		case 1: commerce = commerce + (trait(rules_state, player, commercial) ? 3 : 1); break;
		case 2: commerce = commerce + (trait(rules_state, player, commercial) ? 5 : 2); break;
		default: break;
		}
		// The capital's tile gives 4 at least, another city's 1.
		const int32_t least = here->id == civ3::player(rules_state, here->owner)->capital ? 4 : 1;
		if (commerce < least) commerce = least;
		const int32_t sea = here->largest_adjacent_sea(rules_state);
		if (sea != -1 && rules_state.scenario.map.continents[sea].tile_count > lake_tiles) {
			const auto owner = static_cast<int32_t>(map->tile_xy(x, y)->city_owner(rules_state));
			if (trait(rules_state, owner, seafaring)) ++commerce;
		}
	}
	if (golden_age(rules_state, player) && commerce > 0) ++commerce;
	if (city && commerce > 0)
		commerce = commerce + civ3::player(rules_state, player)->count_wonders_with_flag(rules_state, wonder_commerce, city);
	biq::Government* gov = government_of(rules_state, player);
	if (gov->trade_bonus && commerce > 0) ++commerce;
	if (gov->tile_penalty && commerce > penalty_above) --commerce;
	return std::max<int32_t>(commerce, 0);
}

// Whether the city builds a unit that a mobilized owner's yield counts: of an
// attack, a defence or a bombardment, or of ability 0x10, but a transport
// (of a capacity) only of ability 8 or 0x18.
bool civ3::City::builds_for_mobilization(civ3::GameState& rules_state) {
	City* city = this;
	if (player(rules_state, city->owner)->mobilized != 1) return false;
	if (city->order.type != order_unit) return false;
	biq::UnitType* t = &rules_state.scenario.unit_types[city->order.id];
	if (t->capacity > 0 && !t->has_ability(biq::UnitType::carries_only_aircraft) &&
	    !t->has_ability(biq::UnitType::carries_only_tactical_missiles))
		return false;
	if (t->attack > 0 || t->defence > 0 || t->bombard_strength > 0) return true;
	return t->has_ability(biq::UnitType::nuclear);
}

