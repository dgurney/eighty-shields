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
#include "civ3/override.h"

#include <utility>

CIV3_HAND_WRITTEN(sprite_draw);

namespace {

using civ3::City;
using civ3::Map;
using civ3::Ptr;
using civ3::Tile;
using rc::Cpu;
namespace biq = civ3::biq;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }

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
// The unit abilities the mobilization asks of a transport, and of the others
// [guess: what they are].
constexpr int32_t ability_8 = 8, ability_0x18 = 0x18, ability_0x10 = 0x10;

Tile tile_xy(Cpu& c, const Map& map, int32_t x, int32_t y) {
	return {c, map.call_virtual(c, Map::tile_xy_slot, {u32(x), u32(y)})};
}
bool asks(Cpu& c, const Tile& t, Tile::Slot slot) { return static_cast<uint8_t>(t.call_virtual(c, slot)) != 0; }
bool asks(Cpu& c, const Tile& t, Tile::Slot slot, uint32_t player) {
	return static_cast<uint8_t>(t.call_virtual(c, slot, {player})) != 0;
}

// The game's map's tile at (x, y) by tile_at's index.
Tile game_tile(Cpu& c, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	const uint32_t index = (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
	return civ3::direct<civ3::map::tile>(c, map, static_cast<int32_t>(index));
}

// A field of the tile's TERR record, or of its landmark's: is_landmark asked
// first, then the terrain's type.
template <size_t plain, size_t landmark> int32_t terrain_value(Cpu& c, const Tile& t) {
	const bool is_landmark = asks(c, t, Tile::is_landmark);
	const auto type = static_cast<int32_t>(t.call_virtual(c, Tile::terrain_type));
	const biq::Terrain rec = Ptr<biq::Terrain>(c.mem, civ3::globals::scenario_terrains)[u32(type)];
	return civ3::Field<int32_t>(c.mem, rec.addr + static_cast<uint32_t>(is_landmark ? landmark : plain));
}

biq::Resource good(const Cpu& c, int32_t g) { return Ptr<biq::Resource>(c.mem, civ3::globals::scenario_goods)[u32(g)]; }

bool has_tech(Cpu& c, int32_t player, int32_t tech) {
	return civ3::direct<civ3::players::has_tech>(c, civ3::player(c, u32(player)), tech);
}

// The tile's resource where the player knows its tech, else -1.
int32_t resource_seen(Cpu& c, const Tile& t, int32_t player) {
	if (t.resource() == -1 || !has_tech(c, player, good(c, t.resource()).required_tech())) return -1;
	return t.resource();
}

// The player's civilization's trait, through its record's vtable.
bool trait(Cpu& c, int32_t player, uint32_t which) {
	const int32_t race = civ3::player(c, u32(player)).race();
	const biq::Civilization civ = Ptr<biq::Civilization>(c.mem, civ3::globals::scenario_civilizations)[u32(race)];
	return static_cast<uint8_t>(civ.call_virtual(c, biq::Civilization::has_trait, {which})) != 0;
}

biq::Government government_of(Cpu& c, int32_t player) {
	return Ptr<biq::Government>(c.mem, civ3::globals::scenario_governments)[u32(civ3::player(c, u32(player)).government())];
}

// The railroad's tech, which an irrigated or mined tile with a railroad
// needs for its yield more.
int32_t railroad_tech(const Cpu& c) {
	return Ptr<biq::WorkerJob>(c.mem, civ3::globals::scenario_worker_jobs)[biq::WorkerJob::railroad].required_tech();
}

// A sea tile's landmass, of the game's map's tile there, is a large sea.
bool large_sea(Cpu& c, const Map& map, int32_t x, int32_t y) {
	const auto landmass = static_cast<int16_t>(game_tile(c, x, y).call_virtual(c, Tile::get_landmass));
	return civ3::Continent(c, map.call_virtual(c, Map::continent_slot, {u32(landmass)})).tile_count() > lake_tiles;
}

// The city on the tile at (x, y), by the city list.
City city_there(Cpu& c, const Map& map, int32_t x, int32_t y) {
	return civ3::find_city(civ3::the_city_list(c), static_cast<int16_t>(tile_xy(c, map, x, y).call_virtual(c, Tile::get_city)));
}

// The city's level by its size: 0 a town, 1 a city, 2 a metropolis.
int32_t level_of(Cpu& c, const City& city) {
	const int32_t size = city.population().size();
	if (size > civ3::Field<int32_t>(c.mem, civ3::globals::scenario_city_level_max_size + 4)) return 2;
	return size > civ3::Field<int32_t>(c.mem, civ3::globals::scenario_city_level_max_size) ? 1 : 0;
}

bool golden_age(Cpu& c, int32_t player) { return civ3::the_game(c).turn() < civ3::player(c, u32(player)).golden_age_end(); }

int32_t at_least_0(int32_t v) { return v > 0 ? v : 0; }

} // namespace

namespace civ3::map {

int32_t food_yield_at(Cpu& c, Map map, int32_t x, int32_t y, int32_t, int32_t player, int32_t assume_improved, City city) {
	if (asks(c, tile_xy(c, map, x, y), Tile::has_pollution, 0)) return 0;
	const Tile t = game_tile(c, x, y);
	const int32_t resource = resource_seen(c, t, player);
	int32_t food = terrain_value<offsetof(biq::TerrainLayout, food), offsetof(biq::TerrainLayout, landmark_food)>(c, t);
	if (food > 0 && asks(c, tile_xy(c, map, x, y), Tile::has_craters, 0)) --food;
	if (asks(c, tile_xy(c, map, x, y), Tile::has_irrigation, 0) || assume_improved) {
		const int32_t bonus = terrain_value<offsetof(biq::TerrainLayout, irrigation_bonus),
		                                    offsetof(biq::TerrainLayout, landmark_irrigation_bonus)>(c, t);
		food = plus(food, bonus);
		if (bonus > 0 && (asks(c, tile_xy(c, map, x, y), Tile::has_railroad, 0) || assume_improved) &&
		    has_tech(c, player, railroad_tech(c)))
			++food;
		if (static_cast<int32_t>(tile_xy(c, map, x, y).call_virtual(c, Tile::terrain_type)) == Tile::desert &&
		    trait(c, player, agricultural))
			++food;
	}
	if (resource != -1) food = plus(food, good(c, resource).food());
	if (asks(c, tile_xy(c, map, x, y), Tile::is_water)) {
		if (!large_sea(c, map, x, y)) ++food;
		else if (city) food = plus(food, direct<cities::count_improvements_with_flag>(c, city, sea_food));
	}
	if (direct<tile::has_city>(c, tile_xy(c, map, x, y))) {
		// A city's tile gives the food a citizen eats, whatever it had.
		food = Field<int32_t>(c.mem, globals::scenario_food_per_citizen);
		const auto owner = static_cast<int32_t>(tile_xy(c, map, x, y).call_virtual(c, Tile::city_owner));
		if (trait(c, owner, agricultural)) ++food;
		tile_xy(c, map, x, y).call_virtual(c, Tile::get_city);
	}
	if (government_of(c, player).tile_penalty()) {
		// An agricultural civilization's city with fresh water keeps its food.
		const bool spared = trait(c, player, agricultural) && direct<tile::has_city>(c, tile_xy(c, map, x, y)) &&
		                    static_cast<uint8_t>(map.call_virtual(c, Map::has_fresh_water_slot, {u32(x), u32(y)}));
		if (!spared && food > penalty_above) return at_least_0(food - 1);
	}
	return at_least_0(food);
}

int32_t shield_yield_at(Cpu& c, Map map, int32_t x, int32_t y, int32_t terrain, int32_t player, int32_t assume_improved,
                        City city) {
	if (asks(c, tile_xy(c, map, x, y), Tile::has_pollution, 0)) return 0;
	const int32_t resource = resource_seen(c, game_tile(c, x, y), player);
	int32_t shields =
		terrain_value<offsetof(biq::TerrainLayout, shields), offsetof(biq::TerrainLayout, landmark_shields)>(c, game_tile(c, x, y));
	if (shields > 0 && asks(c, tile_xy(c, map, x, y), Tile::has_craters, 0)) --shields;
	if (asks(c, tile_xy(c, map, x, y), Tile::has_mine, 0) || assume_improved) {
		const int32_t bonus = terrain_value<offsetof(biq::TerrainLayout, mining_bonus),
		                                    offsetof(biq::TerrainLayout, landmark_mining_bonus)>(c, game_tile(c, x, y));
		shields = plus(shields, bonus);
		if (bonus > 0 && (asks(c, tile_xy(c, map, x, y), Tile::has_railroad, 0) || assume_improved) &&
		    has_tech(c, player, railroad_tech(c)))
			++shields;
	}
	if (resource != -1) shields = plus(shields, good(c, resource).shields());
	// Grassland's shield: the terrain the caller gives, and the tile's
	// feature 16.
	if (terrain == Tile::grassland && asks(c, tile_xy(c, map, x, y), Tile::has_feature_16)) ++shields;
	if (asks(c, tile_xy(c, map, x, y), Tile::is_water) && large_sea(c, map, x, y) && city)
		shields = plus(shields, direct<cities::count_improvements_with_flag>(c, city, sea_shields));
	if (const City here = city_there(c, map, x, y)) {
		switch (level_of(c, here)) {
		case 1:
			trait(c, player, industrious);
			++shields;
			break;
		case 2: shields = plus(shields, trait(c, player, industrious) ? 3 : 2); break;
		default: break;
		}
		if (shields < 1) shields = 1;
	}
	if (golden_age(c, player) && shields > 0) ++shields;
	if (city && shields > 0 && static_cast<uint8_t>(direct<cities::builds_for_mobilization>(c, city)) &&
	    city.order().type() == order_unit &&
	    Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(city.order().id().get())].attack())
		++shields;
	if (government_of(c, player).tile_penalty() && shields > penalty_above) --shields;
	return at_least_0(shields);
}

int32_t commerce_yield_at(Cpu& c, Map map, int32_t x, int32_t y, int32_t, int32_t player, int32_t assume_improved,
                          City city) {
	if (asks(c, tile_xy(c, map, x, y), Tile::has_pollution, 0)) return 0;
	const int32_t resource = resource_seen(c, game_tile(c, x, y), player);
	int32_t commerce = terrain_value<offsetof(biq::TerrainLayout, commerce), offsetof(biq::TerrainLayout, landmark_commerce)>(
		c, game_tile(c, x, y));
	if (commerce > 0 && asks(c, tile_xy(c, map, x, y), Tile::has_craters, 0)) --commerce;
	if (asks(c, tile_xy(c, map, x, y), Tile::has_road, 0) || assume_improved)
		commerce = plus(commerce, terrain_value<offsetof(biq::TerrainLayout, road_bonus),
		                                       offsetof(biq::TerrainLayout, landmark_road_bonus)>(c, game_tile(c, x, y)));
	if (resource != -1) commerce = plus(commerce, good(c, resource).commerce());
	if (asks(c, tile_xy(c, map, x, y), Tile::has_river)) ++commerce;
	if (asks(c, tile_xy(c, map, x, y), Tile::is_water) && large_sea(c, map, x, y) && city)
		commerce = plus(commerce, direct<cities::count_improvements_with_flag>(c, city, sea_commerce));
	if (const City here = city_there(c, map, x, y)) {
		switch (level_of(c, here)) {
		case 1: commerce = plus(commerce, trait(c, player, commercial) ? 3 : 1); break;
		case 2: commerce = plus(commerce, trait(c, player, commercial) ? 5 : 2); break;
		default: break;
		}
		// The capital's tile gives 4 at least, another city's 1.
		const int32_t least = here.id() == civ3::player(c, here.owner()).capital() ? 4 : 1;
		if (commerce < least) commerce = least;
		const int32_t sea = direct<cities::largest_adjacent_sea>(c, here);
		if (sea != -1 && the_map(c).continents()[u32(sea)].tile_count() > lake_tiles) {
			const auto owner = static_cast<int32_t>(tile_xy(c, map, x, y).call_virtual(c, Tile::city_owner));
			if (trait(c, owner, seafaring)) ++commerce;
		}
	}
	if (golden_age(c, player) && commerce > 0) ++commerce;
	if (city && commerce > 0)
		commerce = plus(commerce, direct<players::count_wonders_with_flag>(c, civ3::player(c, u32(player)), wonder_commerce, city));
	const biq::Government gov = government_of(c, player);
	if (gov.trade_bonus() && commerce > 0) ++commerce;
	if (gov.tile_penalty() && commerce > penalty_above) --commerce;
	return at_least_0(commerce);
}

// The yields' icons, among the domestic advisor's: none, shields, commerce
// and food, and the three highlighted.
namespace {
constexpr uint32_t no_yield_icon = 4, shield_icon = 12, commerce_icon = 13, food_icon = 14, highlighted = 7;
Sprite yield_icon(const rc::Cpu& c, uint32_t k) { return {c, globals::domestic_icons + Sprite::size * k}; }
} // namespace

void draw_tile_yields(rc::Cpu& c, Map map, Surface surface, int32_t x, int32_t y, int32_t sx, int32_t sy, int32_t player,
                      bool highlight) {
	using Yield = int32_t (*)(rc::Cpu&, Map, int32_t, int32_t, int32_t, int32_t, int32_t, City);
	// The city whose area the tile is in, of the game's map (which every
	// caller passes).
	const auto worker = [&] {
		const Map world = the_map(c);
		const int32_t index = static_cast<int32_t>((static_cast<uint32_t>(world.width() >> 1) * static_cast<uint32_t>(y) +
		                                            ((static_cast<uint32_t>(x) & 0xffff) >> 1)) &
		                                           0xffff);
		return find_city(the_city_list(c), direct<tile>(c, world, index).city_area());
	};
	// Each yield of the tile for the player, as the city that works it gets it.
	const auto yield = [&]<Yield fn>() {
		const City city = worker();
		const uint32_t t = map.call_virtual(c, Map::tile_xy_slot, {static_cast<uint32_t>(x), static_cast<uint32_t>(y)});
		const auto terrain = static_cast<int32_t>(call_virtual(c, t, Tile::terrain_type));
		return direct<fn>(c, map, x, y, terrain, player, 0, city);
	};
	const int32_t food = yield.operator()<food_yield_at>();
	const int32_t shields = yield.operator()<shield_yield_at>();
	const int32_t commerce = yield.operator()<commerce_yield_at>();
	const int32_t total = food + shields + commerce;
	const Sprite food_sprite = yield_icon(c, food_icon), shield_sprite = yield_icon(c, shield_icon),
	             commerce_sprite = yield_icon(c, commerce_icon);
	int32_t width = yield_icon(c, no_yield_icon).width();
	if (total) {
		width = 0;
		// The icons' trimmed widths (the no-yield icon's is its cut one).
		if (food > 0) width = food_sprite.trimmed_width() * food;
		if (shields > 0) width += shield_sprite.trimmed_width() * shields;
		if (commerce > 0) width += commerce_sprite.trimmed_width() * commerce;
	}
	const int32_t half = width >> 1;
	// Half a tile on the screen, zoomed out or not.
	const auto half_tile = [&] { return (static_cast<uint8_t>(map.call_virtual(c, Map::zoomed_slot)) ? 0x40 : 0x80) >> 1; };
	int32_t at = sx - (half < half_tile() - 5 ? half : half_tile() - 5);
	const int32_t top = sy - (food_sprite.height() >> 1);
	const auto draw = [&](uint32_t k, int32_t px) {
		call_method(c, civ3_sprite_draw, yield_icon(c, highlight ? k + highlighted : k).addr,
		            {surface.addr, static_cast<uint32_t>(px), static_cast<uint32_t>(top), 0});
	};
	const std::pair<uint32_t, int32_t> rows[] = {{food_icon, food}, {shield_icon, shields}, {commerce_icon, commerce}};
	if (half_tile() >= half) {
		// Each icon at its origin, next to the last.
		for (const auto& [k, n] : rows) {
			const Sprite icon = yield_icon(c, k);
			for (int32_t i = 0; i < n; ++i) {
				at -= icon.origin_x();
				draw(k, at);
				at += icon.origin_x() + icon.trimmed_width();
			}
		}
	} else {
		// Squeezed into the tile less 10, overlapping by up to 16 a step.
		const int32_t room = (static_cast<uint8_t>(map.call_virtual(c, Map::zoomed_slot)) ? 0x40 : 0x80) - 10;
		int32_t step = 0x10;
		if (total > 1 && total * 0x10 > room) {
			step = (room - 0x10) / (total - 1);
			step = step < 1 ? 1 : step > 0x10 ? 0x10 : step;
		}
		for (const auto& [k, n] : rows)
			for (int32_t i = 0; i < n; ++i, at += step) draw(k, at);
	}
	if (!total) call_method(c, civ3_sprite_draw, yield_icon(c, no_yield_icon).addr, {surface.addr, static_cast<uint32_t>(at), static_cast<uint32_t>(top), 0});
}

} // namespace civ3::map

namespace civ3::cities {

// Whether the city builds a unit that a mobilized owner's yield counts: of an
// attack, a defence or a bombardment, or of ability 0x10, but a transport
// (of a capacity) only of ability 8 or 0x18.
bool builds_for_mobilization(Cpu& c, City city) {
	if (player(c, city.owner()).mobilized() != 1) return false;
	if (city.order().type() != order_unit) return false;
	const biq::UnitType t = Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(city.order().id().get())];
	if (t.capacity() > 0 && !direct<biq::unit_type::has_ability>(c, t, ability_8) &&
	    !direct<biq::unit_type::has_ability>(c, t, ability_0x18))
		return false;
	if (t.attack() > 0 || t.defence() > 0 || t.bombard_strength() > 0) return true;
	return direct<biq::unit_type::has_ability>(c, t, ability_0x10);
}

} // namespace civ3::cities

CIV3_ADAPTER(map_food_yield_at, civ3::map::food_yield_at);
CIV3_ADAPTER(map_draw_tile_yields, civ3::map::draw_tile_yields);
CIV3_ADAPTER(map_shield_yield_at, civ3::map::shield_yield_at);
CIV3_ADAPTER(map_commerce_yield_at, civ3::map::commerce_yield_at);
CIV3_ADAPTER(city_builds_for_mobilization, civ3::cities::builds_for_mobilization);
