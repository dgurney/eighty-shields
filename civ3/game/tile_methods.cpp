// The tile's methods (civ3/include/civ3/game/tile.h): the vtable's slots of
// the tile and its base but their constructors, resets and records
// (civ3/game/tile.cpp), and the methods outside the vtable that the road
// methods and the path search call.

#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/map.h"
#include "civ3/game/map_sight.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/city.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/guest/override.h"


namespace {

using civ3::Tile;
using rc::Cpu;

// No coordinates, for the flag methods: nothing on the map's display to
// update.
constexpr uint32_t nowhere = 0xFFFFFFFFu;
// The terrain's bits of the terrain flags, its type's and its base's.
constexpr uint32_t type_bits = 0xF000, base_bits = 0x0F00;
constexpr uint32_t type_shift = 12, base_shift = 8;
// The features of the rivers, of a landmark, a pine forest and a snowcap.
constexpr uint32_t river_features = 0x0F000000;
constexpr uint32_t landmark_feature = 1u << 29, pine_feature = 1u << 21, snow_feature = 1u << 20;
constexpr uint32_t feature_19_bit = 1u << 19;
// The overlays that a fortress or a barricade, an airfield, a radar tower
// and an outpost keep; each excludes the others, and the last three the
// first two.
constexpr uint32_t keeps_with_fort = 0x1FFFFFFF, keeps_with_airfield = 0x2FFFFFEF;
constexpr uint32_t keeps_with_radar = 0x4FFFFFEF, keeps_with_outpost = 0x8FFFFFEF;
// The barbarian tribe that a camp gets [guess: the barbarians'].
constexpr int16_t camp_tribe = 0x4b;
// The tiles around (x, y) that the tile's set_terrain_at redraws: the tile
// and its first two rings.
constexpr int32_t redrawn_tiles = 25;
// The tiles of a city's area, and the overlays a city's yields count:
// roads, railroads, mines and irrigation.
constexpr int32_t city_area_tiles = 21;
constexpr uint32_t road_bits = Tile::road | Tile::railroad;
constexpr uint32_t yield_overlays = Tile::road | Tile::railroad | Tile::mine | Tile::irrigation;


// A has_ method of the overlays: a bit of get_overlays(player).
bool overlay_bit(Cpu& c, const Tile& t, uint32_t player, uint32_t bit) {
	return (::civ3::Tile(c, t.addr).get_overlays(c, player) & bit) != 0;
}
bool feature_bit(Cpu& c, const Tile& t, uint32_t bit) {
	return (::civ3::Tile(c, t.addr).get_features(c) & bit) != 0;
}
int32_t terrain_type_of(Cpu& c, const Tile& t) { return static_cast<int32_t>(::civ3::Tile(c, t.addr).terrain_type(c)); }
int32_t base_terrain_of(Cpu& c, const Tile& t) { return static_cast<int32_t>(::civ3::Tile(c, t.addr).base_terrain(c)); }

void put_flags(Cpu& c, const Tile& t, Tile::Flags kind, uint32_t mask) {
	::civ3::Tile(c, t.addr).set_flags(c, static_cast<int32_t>(kind), mask, static_cast<int32_t>(nowhere), static_cast<int32_t>(nowhere));
}
void drop_flags(Cpu& c, const Tile& t, Tile::Flags kind, uint32_t mask) {
	::civ3::Tile(c, t.addr).clear_flags(c, static_cast<int32_t>(kind), mask, static_cast<int32_t>(nowhere), static_cast<int32_t>(nowhere));
}

bool on_map(const Cpu& c, int32_t x, int32_t y) {
	const civ3::Map m = civ3::the_map(c);
	return x >= 0 && x < m.width() && y >= 0 && y < m.height();
}

// The trade network told of a road's change at (x, y) [guess: it updates
// the routes there].
void road_changed(Cpu& c, int32_t x, int32_t y) {
	civ3::direct_at<civ3::trade_net::road_changed>(c, 0, civ3::the_trade_net(c), x, y);
}

// The city whose area the tile is in, recomputed, and its method 0x38.
void recompute_area(Cpu& c, const Tile& t) {
	const civ3::City city = civ3::find_city(civ3::the_city_list(c), t.city_area());
	if (!city) return;
	civ3::direct<civ3::cities::recompute_yields_and_happiness>(c, city);
	city.assign_citizens(c, 0);
}

civ3::Ptr<civ3::biq::Terrain> terrains(const Cpu& c) { return civ3::the_scenario(c).terrains(); }
civ3::Ptr<civ3::biq::WorkerJob> worker_jobs(const Cpu& c) {
	return civ3::the_scenario(c).worker_jobs();
}

// The owner of the object with the id in a list of the colonies, airbases,
// radar towers or outposts, or -1.
int32_t building_owner_in(const Cpu& c, civ3::IdList list, int16_t id) {
	const uint32_t b = list.object(id);
	return b ? civ3::MapBuilding(c, b).owner() : -1;
}

// The tile's road and railroad: none where the owner of the city or colony
// on it lacks the tech of the worker job, else the base's method.
template <auto base_method>
bool owners_way(Cpu& c, const Tile& t, uint32_t player, civ3::biq::WorkerJob::Job job) {
	int32_t owner = -1;
	bool owned = true;
	if (civ3::direct<civ3::tile::has_city>(c, t))
		owner = static_cast<int32_t>(::civ3::Tile(c, t.addr).city_owner(c));
	else if (civ3::direct<civ3::tile::has_colony>(c, t))
		owner = static_cast<int32_t>(::civ3::Tile(c, t.addr).building_owner(c));
	else
		owned = false;
	if (owned && owner != -1) {
		const int32_t tech = worker_jobs(c)[static_cast<uint32_t>(job)].required_tech();
		if (!civ3::direct<civ3::players::has_tech>(c, civ3::player(c, static_cast<uint32_t>(owner)), tech))
			return false;
	}
	return civ3::direct<base_method>(c, t, player);
}

// A value of the terrain's TERR record at `plain`, or for a landmark tile
// its landmark's at `landmark`; the original reads the landmark's through
// the record's getter.
template <auto plain, auto landmark> int32_t terrain_value(Cpu& c, const Tile& t) {
	const bool is_landmark = static_cast<uint8_t>(::civ3::Tile(c, t.addr).is_landmark(c)) != 0;
	const civ3::biq::Terrain rec = terrains(c)[static_cast<uint32_t>(terrain_type_of(c, t))];
	return is_landmark ? (rec.*landmark)().get() : (rec.*plain)().get();
}

// The TERR record of the terrain (terrain_rule_70 and 74), which the map's
// record lookup writes to a local whose address it gets, below which the
// calls are: the slot that the original's `push ecx` reserves, so `this`
// until the lookup writes it. The original reads the lookup's slot before it
// asks for the terrain.
civ3::biq::Terrain terrain_record(Cpu& c, const Tile& t) {
	civ3::Local<uint32_t> record = civ3::Frame(c).local<uint32_t>(4);
	record = t.addr;
	const auto lookup = civ3::tile_rules_map(c)->capture_scenario_record(c);
	const int32_t type = t.terrain_type_at(c, 4);
	lookup(c, 4, *civ3::tile_rules_map(c), civ3::biq::Terrain::tag, type, record.ptr());
	return {c, record.get()};
}
int32_t or_base(Cpu& c, const Tile& t, int32_t type) { return type == Tile::any ? base_terrain_of(c, t) : type; }

} // namespace

namespace civ3::tile {

uint32_t terrain_flags(Cpu&, Tile t) { return t.flags()[Tile::terrain]; }

void set_land_base(Cpu& c, Tile t, int32_t type) {
	drop_flags(c, t, Tile::terrain, base_bits);
	put_flags(c, t, Tile::terrain,
	          type < Tile::flood_plain ? static_cast<uint32_t>(type) << base_shift : Tile::grassland << base_shift);
}

void set_water_base(Cpu& c, Tile t, int32_t type) {
	drop_flags(c, t, Tile::terrain, base_bits);
	const int32_t base = type < Tile::coast ? int32_t{Tile::coast} : type >= Tile::any ? int32_t{Tile::ocean} : type;
	put_flags(c, t, Tile::terrain, static_cast<uint32_t>(base) << base_shift);
}

void set_terrain(Cpu& c, Tile t, int32_t type) {
	drop_flags(c, t, Tile::terrain, type_bits);
	if (type == Tile::any) type = base_terrain_of(c, t);
	put_flags(c, t, Tile::terrain, static_cast<uint32_t>(type) << type_shift);
}

// The old format's terrain types are mapped in the order coast, volcano and
// marsh, each test of the type it has after the one before.
void upgrade(Cpu& c, Tile t, bool old_format) {
	const int8_t version = t.version();
	if (version < 5) t.unknown_34() = 0;
	if (old_format || version < 4) {
		const uint32_t old = t.old_flags();
		t.flags()[Tile::overlays] = old & 0xE00000FF;
		t.flags()[Tile::terrain] = old & 0x0000FF00;
		if (old_format) {
			t.flags()[Tile::features] = old & 0x5FFF0000;
			if (terrain_type_of(c, t) == Tile::coast) {
				::civ3::Tile(c, t.addr).set_water_base(c, static_cast<int32_t>(Tile::ocean));
				::civ3::Tile(c, t.addr).set_terrain(c, static_cast<int32_t>(Tile::ocean));
			}
			if (terrain_type_of(c, t) == Tile::volcano) {
				::civ3::Tile(c, t.addr).set_water_base(c, static_cast<int32_t>(Tile::sea));
				::civ3::Tile(c, t.addr).set_terrain(c, static_cast<int32_t>(Tile::sea));
			}
			if (terrain_type_of(c, t) == Tile::marsh) {
				::civ3::Tile(c, t.addr).set_water_base(c, static_cast<int32_t>(Tile::grassland));
				::civ3::Tile(c, t.addr).set_terrain(c, static_cast<int32_t>(Tile::coast));
			}
		} else {
			t.flags()[Tile::features] = old & 0x5FFF8000;
		}
	}
	t.version() = Tile::current_version;
}

bool has_airfield(Cpu& c, Tile t, uint32_t player) { return overlay_bit(c, t, player, Tile::airfield); }
bool has_camp(Cpu& c, Tile t, uint32_t player) { return overlay_bit(c, t, player, Tile::camp); }
bool is_chokepoint(Cpu& c, Tile t) { return feature_bit(c, t, 1u << 23); }

int32_t stage(Cpu&, Tile t) {
	const int8_t v = t.version();
	return v >= 2 && v <= 4 ? v : 0;
}
bool in_stage(Cpu&, Tile t) { return t.version() >= 2 && t.version() <= 4; }
void set_stage(Cpu&, Tile t, int32_t v) { t.version() = static_cast<int8_t>(v >= 2 && v <= 4 ? v : 0); }

bool is_pine_forest(Cpu& c, Tile t) { return terrain_type_of(c, t) == Tile::forest && feature_bit(c, t, pine_feature); }
bool has_fortress(Cpu& c, Tile t, uint32_t player) { return overlay_bit(c, t, player, Tile::fortress); }
bool has_barricade(Cpu& c, Tile t, uint32_t player) { return overlay_bit(c, t, player, Tile::barricade); }
bool has_goody_hut(Cpu& c, Tile t, uint32_t player) { return overlay_bit(c, t, player, Tile::goody_hut); }
bool is_hills_or_mountains(Cpu& c, Tile t) {
	return terrain_type_of(c, t) == Tile::hills || terrain_type_of(c, t) == Tile::mountains;
}
bool has_irrigation(Cpu& c, Tile t, uint32_t player) { return overlay_bit(c, t, player, Tile::irrigation); }
bool has_mine(Cpu& c, Tile t, uint32_t player) { return overlay_bit(c, t, player, Tile::mine); }
bool has_outpost(Cpu& c, Tile t, uint32_t player) { return overlay_bit(c, t, player, Tile::outpost); }
bool has_pollution(Cpu& c, Tile t, uint32_t player) { return overlay_bit(c, t, player, Tile::pollution); }
bool has_craters(Cpu& c, Tile t, uint32_t player) { return overlay_bit(c, t, player, Tile::craters); }
bool has_pollution_or_craters(Cpu& c, Tile t, uint32_t player) {
	return t.has_pollution(c, player) || t.has_craters(c, player);
}
bool has_river(Cpu& c, Tile t) { return static_cast<uint8_t>(::civ3::Tile(c, t.addr).get_rivers(c)) != 0; }
bool has_building(Cpu& c, Tile t) { return t.get_building(c) != -1; }
bool has_feature_16(Cpu& c, Tile t) { return feature_bit(c, t, 1u << 16); }
bool has_feature_15(Cpu& c, Tile t) { return feature_bit(c, t, 1u << 15); }
bool is_snowcapped(Cpu& c, Tile t) {
	return terrain_type_of(c, t) == Tile::mountains && feature_bit(c, t, snow_feature);
}
bool is_landmark(Cpu& c, Tile t) { return feature_bit(c, t, landmark_feature); }

void set_landmark(Cpu&, Tile t, bool on) {
	const uint32_t features = t.flags()[Tile::features];
	t.flags()[Tile::features] = on ? features | landmark_feature : features & ~landmark_feature;
}

bool has_feature_19(Cpu& c, Tile t) { return feature_bit(c, t, feature_19_bit); }
bool has_radar(Cpu& c, Tile t, uint32_t player) { return overlay_bit(c, t, player, Tile::radar); }
bool has_victory_location(Cpu& c, Tile t) { return t.get_victory_location(c) != -1; }
bool is_water(Cpu& c, Tile t) { return terrain_type_of(c, t) >= Tile::coast && terrain_type_of(c, t) < Tile::any; }
int32_t get_unknown_24(Cpu&, Tile t) { return t.unknown_24(); }
uint8_t get_rivers(Cpu&, Tile t) { return t.rivers(); }
uint8_t get_territory(Cpu&, Tile t) { return t.territory(); }
int32_t get_art(Cpu&, Tile t) { return t.art(); }
uint32_t get_features(Cpu&, Tile t) { return t.flags()[Tile::features]; }
int16_t get_barbarian_tribe(Cpu&, Tile t) { return t.barbarian_tribe(); }
int16_t get_city(Cpu&, Tile t) { return t.city(); }
int16_t get_landmass(Cpu&, Tile t) { return t.landmass(); }
int16_t get_building(Cpu&, Tile t) { return t.building(); }
int16_t get_victory_location(Cpu&, Tile t) { return t.victory_location(); }
int32_t base_terrain(Cpu& c, Tile t) {
	return static_cast<int32_t>(::civ3::Tile(c, t.addr).terrain_flags(c) >> base_shift & 0xF);
}
int32_t terrain_type(Cpu& c, Tile t) {
	return static_cast<int32_t>(::civ3::Tile(c, t.addr).terrain_flags(c) >> type_shift & 0xF);
}

void clear_rivers(Cpu& c, Tile t, uint8_t mask) {
	t.rivers() = static_cast<uint8_t>(t.rivers() & ~mask);
	if (!t.rivers()) ::civ3::Tile(c, t.addr).remove_river(c);
}

void remove_river(Cpu& c, Tile t) {
	t.rivers() = 0;
	drop_flags(c, t, Tile::features, river_features);
	if (terrain_type_of(c, t) == Tile::flood_plain) ::civ3::Tile(c, t.addr).set_terrain(c, static_cast<int32_t>(Tile::desert));
}

void set_art(Cpu&, Tile t, int32_t v) { t.art() = v; }
void set_barbarian_tribe(Cpu&, Tile t, int16_t v) { t.barbarian_tribe() = v; }

void set_city(Cpu&, Tile t, int16_t id) {
	if (id != -1) t.unknown_24() = 0;
	t.city() = id;
}

void set_landmass(Cpu&, Tile t, int16_t v) { t.landmass() = v; }
void set_unknown_24(Cpu&, Tile t, int32_t v) { t.unknown_24() = v; }

void add_rivers(Cpu& c, Tile t, uint8_t mask) {
	t.rivers() = static_cast<uint8_t>(t.rivers() | mask);
	if (terrain_type_of(c, t) == Tile::desert) ::civ3::Tile(c, t.addr).set_terrain(c, static_cast<int32_t>(Tile::flood_plain));
}

void set_building(Cpu&, Tile t, int16_t id) {
	if (id != -1) t.unknown_24() = 0;
	t.building() = id;
}

int32_t get_unknown_34(Cpu&, Tile t) { return t.unknown_34(); }
void set_unknown_34(Cpu&, Tile t, int32_t v) { t.unknown_34() = v; }
void set_unit(Cpu&, Tile t, int32_t id) { t.unit() = id; }
void set_territory(Cpu&, Tile t, uint8_t player) { t.territory() = player; }
void set_victory_location(Cpu&, Tile t, int16_t v) { t.victory_location() = v; }

// The original inlines has_colony for the colony, and returns the byte
// that the has_ methods it calls leave in al.
uint8_t has_improvement(Cpu& c, Tile t, uint32_t which) {
	switch (which) {
	case river:
		return static_cast<uint8_t>(::civ3::Tile(c, t.addr).has_river(c)) != 0 ||
		       (::civ3::Tile(c, t.addr).get_features(c) & river_features) != 0;
	case goody_hut: return t.has_goody_hut(c, 0);
	case camp: return t.has_camp(c, 0);
	case fortress: return t.has_fortress(c, 0);
	case irrigation: return t.has_irrigation(c, 0);
	case mine: return t.has_mine(c, 0);
	case railroad: return t.has_railroad(c, 0);
	case road: return t.has_road(c, 0);
	case pollution: return t.has_pollution(c, 0);
	case feature_19: return t.has_feature_19(c);
	case colony:
		return t.get_building(c) != -1 && !t.has_airfield(c, 0) &&
		       !t.has_radar(c, 0) && !t.has_outpost(c, 0);
	case airfield: return t.has_airfield(c, 0);
	case radar: return t.has_radar(c, 0);
	case outpost: return t.has_outpost(c, 0);
	case barricade: return t.has_barricade(c, 0);
	case victory_location: return t.has_victory_location(c);
	case unknown_24: return static_cast<uint32_t>(::civ3::Tile(c, t.addr).get_unknown_24(c)) != 0;
	case craters: return t.has_craters(c, 0);
	default: return 0;
	}
}

int32_t terrain_rule_70(Cpu& c, Tile t) {
	const int32_t job = terrain_record(c, t).worker_job();
	if (job == -1) return -1;
	return or_base(c, t, tile_rules_map(c)->jobs()[static_cast<uint32_t>(job)].changes_terrain());
}

int32_t terrain_rule_74(Cpu& c, Tile t) { return or_base(c, t, terrain_record(c, t).pollution_effect()); }

void add_improvement(Cpu& c, Tile t, uint32_t which) {
	switch (which) {
	case goody_hut: put_flags(c, t, Tile::overlays, Tile::goody_hut); break;
	case camp:
		put_flags(c, t, Tile::overlays, Tile::camp);
		t.set_barbarian_tribe(c, static_cast<uint32_t>(camp_tribe));
		break;
	case fortress: put_flags(c, t, Tile::overlays, Tile::fortress); break;
	case irrigation: put_flags(c, t, Tile::overlays, Tile::irrigation); break;
	case mine: put_flags(c, t, Tile::overlays, Tile::mine); break;
	case railroad: put_flags(c, t, Tile::overlays, Tile::railroad); break;
	case road: put_flags(c, t, Tile::overlays, Tile::road); break;
	case pollution: put_flags(c, t, Tile::overlays, Tile::pollution); break;
	case feature_19: put_flags(c, t, Tile::features, feature_19_bit); break;
	case barricade: put_flags(c, t, Tile::overlays, Tile::barricade); break;
	case unknown_24: ::civ3::Tile(c, t.addr).set_unknown_24(c, 1); break;
	case craters: put_flags(c, t, Tile::overlays, Tile::craters); break;
	default: break;
	}
}

void remove_improvement(Cpu& c, Tile t, uint32_t which) {
	switch (which) {
	case river: ::civ3::Tile(c, t.addr).remove_river(c); break;
	case goody_hut: drop_flags(c, t, Tile::overlays, Tile::goody_hut); break;
	case camp:
		drop_flags(c, t, Tile::overlays, Tile::camp);
		t.set_barbarian_tribe(c, -1);
		break;
	case fortress: drop_flags(c, t, Tile::overlays, Tile::fortress); break;
	case irrigation: drop_flags(c, t, Tile::overlays, Tile::irrigation); break;
	case mine: drop_flags(c, t, Tile::overlays, Tile::mine); break;
	case railroad: drop_flags(c, t, Tile::overlays, Tile::railroad); break;
	case road: drop_flags(c, t, Tile::overlays, Tile::road); break;
	case pollution: drop_flags(c, t, Tile::overlays, Tile::pollution); break;
	case feature_19: drop_flags(c, t, Tile::features, feature_19_bit); break;
	case colony: t.set_building(c, -1); break;
	case airfield:
		t.set_building(c, -1);
		drop_flags(c, t, Tile::overlays, Tile::airfield);
		break;
	case radar:
		t.set_building(c, -1);
		drop_flags(c, t, Tile::overlays, Tile::radar);
		break;
	case outpost:
		t.set_building(c, -1);
		drop_flags(c, t, Tile::overlays, Tile::outpost);
		break;
	case barricade: drop_flags(c, t, Tile::overlays, Tile::barricade); break;
	case victory_location: t.set_victory_location(c, -1); break;
	case unknown_24: ::civ3::Tile(c, t.addr).set_unknown_24(c, 0); break;
	case craters: drop_flags(c, t, Tile::overlays, Tile::craters); break;
	default: break;
	}
}

Tile scalar_deleting_destructor(Cpu& c, Tile t, uint32_t flags) {
	direct<destruct>(c, t);
	if (flags & 1) direct<crt::operator_delete>(c, t.addr);
	return t;
}

Tile io_delete(Cpu& c, uint32_t io, uint32_t flags) {
	return direct<scalar_deleting_destructor>(c, Tile(c, io - static_cast<uint32_t>(offsetof(Tile::Layout, io))), flags);
}

bool has_railroad(Cpu& c, Tile t, uint32_t player) {
	return owners_way<base::has_railroad>(c, t, player, biq::WorkerJob::railroad);
}
bool has_road(Cpu& c, Tile t, uint32_t player) {
	return owners_way<base::has_road>(c, t, player, biq::WorkerJob::road);
}

// The player's bit is taken modulo 32, as `shl` takes it.
uint32_t get_overlays(Cpu& c, Tile t, uint32_t player) {
	const uint8_t p = static_cast<uint8_t>(player);
	const uint32_t seen = t.visible_by_recon() | t.visible()[2] | t.visible()[1] | t.visible()[0];
	if (p && !(seen & 1u << (p & 31))) return t.seen_overlays()[p];
	return base::get_overlays(c, t, p ? player : 0);
}

// get_city twice, and the city list's lookup inlined.
int32_t city_owner(Cpu& c, Tile t) {
	if (static_cast<int16_t>(t.get_city(c)) == -1) return -1;
	const City city = find_city(the_city_list(c), static_cast<int16_t>(t.get_city(c)));
	return city ? city.owner() : -1;
}

// The list of the building's kind, by the first of its has_ methods that is
// true; has_colony asks them again.
int32_t building_owner(Cpu& c, Tile t) {
	if (!(static_cast<uint8_t>(::civ3::Tile(c, t.addr).has_building(c)) != 0)) return -1;
	const auto owner = [&](IdList list) { return building_owner_in(c, list, t.get_building(c)); };
	if (t.has_airfield(c, 0)) return owner(airbases(c));
	if (t.has_radar(c, 0)) return owner(radar_towers(c));
	if (t.has_outpost(c, 0)) return owner(outposts(c));
	return direct<has_colony>(c, t) ? owner(colonies(c)) : -1;
}

// The tiles around (x, y) are those of neighbor_offset, wrapped once where
// the map wraps; the original keeps the offsets in its x and y argument
// slots, dy in x's and dx in y's, and reads the map's size each time.
void set_terrain_at(Cpu& c, Tile t, int32_t type, int32_t x, int32_t y) {
	direct<base::set_terrain_at>(c, t, type, x, y);
	const City city = find_city(the_city_list(c), t.city_area());
	if (city) {
		direct<cities::recompute_yields_and_happiness>(c, city);
		city.assign_citizens(c, 0);
	}
	const Map m = the_map(c);
	if (x < 0 || x >= m.width() || y < 0 || y >= m.height()) return;
	const gaddr<int32_t> dx = civ3::Frame(c).arg<int32_t>(2).ptr(), dy = civ3::Frame(c).arg<int32_t>(1).ptr();
	for (int32_t n = 0; n < redrawn_tiles; ++n) {
		direct<map::neighbor_offset>(c, n, dx, dy);
		const int32_t width = m.width();
		const uint32_t wrap = m.wrap_flags();
		int32_t nx = civ3::deref(c, dx) + x;
		if (wrap & Map::wraps_x) {
			if (nx < 0) nx += width;
			else if (nx >= width) nx -= width;
		}
		int32_t ny = civ3::deref(c, dy) + y;
		const int32_t height = m.height();
		if (wrap & Map::wraps_y) {
			if (ny < 0) ny += height;
			else if (ny >= height) ny -= height;
		}
		if (nx >= 0 && nx < width && ny >= 0 && ny < height)
			civ3::direct<civ3::map::refresh_tile>(c, civ3::Map(c, m.addr), nx, ny);
	}
}

// A road added or removed for player 0 (kind 0, the road's or the
// railroad's bit) tells the trade network at (x, y); a change of the
// overlays that the yields count recomputes the city whose area the tile is
// in, and of pollution the city there or those around: the first stops
// working the tile once it is polluted, the second recompute when it is
// cleaned.
void set_flags(Cpu& c, Tile t, int32_t kind, uint32_t mask, int32_t x, int32_t y) {
	const bool road_added = kind == static_cast<int32_t>(Tile::overlays) && (mask & road_bits) &&
	                        !(::civ3::Tile(c, t.addr).get_overlays(c, 0) & Tile::road);
	direct<base::set_flags>(c, t, kind, mask, x, y);
	if (road_added && on_map(c, x, y)) road_changed(c, x, y);
	if (mask & yield_overlays) recompute_area(c, t);
	if (!(mask & Tile::pollution) || !on_map(c, x, y)) return;
	const City city = find_city(the_city_list(c), t.city_area());
	if (!city) return;
	direct<cities::recompute_yields_and_happiness>(c, city);
	const uint32_t n = static_cast<uint32_t>(civ3::direct_at<civ3::map::neighbor_index>(c, 0, the_map(c), city.x(),
		city.y(), x, y, static_cast<int32_t>(city_area_tiles)));
	civ3::direct_at<civ3::cities::stop_working_tile>(c, 0, civ3::City(c, city.addr), static_cast<int32_t>(n));
	city.assign_citizens(c, 0);
}

// The offsets of the tiles around (x, y) are kept in kind's argument slot
// (dx) and a local 4 below the entry esp (dy), and the calls are below them.
void clear_flags(Cpu& c, Tile t, int32_t kind, uint32_t mask, int32_t x, int32_t y) {
	constexpr uint32_t depth = 4;
	const bool road_removed = kind == static_cast<int32_t>(Tile::overlays) && (mask & road_bits) &&
	                          (::civ3::Tile(c, t.addr).get_overlays(c, 0) & Tile::road);
	direct<base::clear_flags>(c, t, kind, mask, x, y);
	if (road_removed && on_map(c, x, y)) road_changed(c, x, y);
	if (mask & yield_overlays) recompute_area(c, t);
	if (!(mask & Tile::pollution) || !on_map(c, x, y)) return;
	const gaddr<int32_t> dx = civ3::Frame(c).arg<int32_t>(0).ptr(), dy = civ3::Frame(c).local<int32_t>(4).ptr();
	for (int32_t n = 1; n < city_area_tiles; ++n) {
		direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
		const Map m = the_map(c);
		const uint32_t wrap = m.wrap_flags();
		const int32_t width = m.width();
		int32_t nx = static_cast<int32_t>(static_cast<uint32_t>(civ3::deref(c, dx)) + static_cast<uint32_t>(x));
		if (wrap & Map::wraps_x) {
			if (nx < 0) nx += width;
			else if (nx >= width) nx -= width;
		}
		int32_t ny = static_cast<int32_t>(static_cast<uint32_t>(civ3::deref(c, dy)) + static_cast<uint32_t>(y));
		const int32_t height = m.height();
		if (wrap & Map::wraps_y) {
			if (ny < 0) ny += height;
			else if (ny >= height) ny -= height;
		}
		if (nx < 0 || nx >= width || ny < 0 || ny >= height) continue;
		const City city = direct_at<map::city_at>(c, depth, nx, ny);
		if (!city) continue;
		direct_at<cities::recompute_yields_and_happiness>(c, depth, city);
		city.assign_citizens_at(c, depth, 0);
	}
}

void set_resource(Cpu& c, Tile t, int32_t v) {
	direct<base::set_resource>(c, t, v);
	recompute_area(c, t);
}

namespace base {

// The base's destructor (0x005e9890): its vtable.
void destruct(Cpu&, Tile t) { t.vtable() = CIV3_VTABLE(tile_base_vtable); }

Tile scalar_deleting_destructor(Cpu& c, Tile t, uint32_t flags) {
	t.vtable() = CIV3_VTABLE(tile_base_vtable);
	if (flags & 1) direct<crt::operator_delete>(c, t.addr);
	return t;
}

bool has_railroad(Cpu& c, Tile t, uint32_t player) { return overlay_bit(c, t, player, Tile::railroad); }
bool has_road(Cpu& c, Tile t, uint32_t player) { return overlay_bit(c, t, player, Tile::road); }
uint32_t get_overlays(Cpu&, Tile t, uint32_t) { return t.flags()[Tile::overlays]; }

void clear_flags(Cpu&, Tile t, int32_t kind, uint32_t mask, int32_t, int32_t) {
	Field<uint32_t> f = t.flags()[static_cast<uint32_t>(kind)];
	f = f & ~mask;
	if (kind == Tile::overlays && (mask & Tile::road)) f = f & ~Tile::railroad;
}

void set_flags(Cpu&, Tile t, int32_t kind, uint32_t mask, int32_t, int32_t) {
	Field<uint32_t> f = t.flags()[static_cast<uint32_t>(kind)];
	f = f | mask;
	if (kind != Tile::overlays) return;
	if (mask & Tile::railroad) f = f | Tile::road;
	if (mask & Tile::mine) f = f & ~Tile::irrigation;
	if (mask & Tile::irrigation) f = f & ~Tile::mine;
	if (mask & (Tile::fortress | Tile::barricade)) f = f & keeps_with_fort;
	if (mask & Tile::airfield) f = f & keeps_with_airfield;
	if (mask & Tile::radar) f = f & keeps_with_radar;
	if (mask & Tile::outpost) f = f & keeps_with_outpost;
	if (mask & Tile::camp) t.unknown_24() = 0;
	if (mask & Tile::goody_hut) t.unknown_24() = 0;
}

void set_resource(Cpu&, Tile t, int32_t v) { t.resource() = v; }

int32_t city_owner(Cpu& c, Tile t) {
	::civ3::Tile(c, t.addr).get_city(c);
	return -1;
}

int32_t building_owner(Cpu& c, Tile t) {
	::civ3::Tile(c, t.addr).get_building(c);
	return -1;
}

// A desert with a river is a flood plain on a desert. Land types below a
// flood plain are their own base, a flood plain's is desert, a forest keeps
// a land base other than desert and the others are on grassland; water is
// on its own base.
void set_terrain_at(Cpu& c, Tile t, int32_t type, int32_t x, int32_t y) {
	if (type == Tile::desert && static_cast<uint8_t>(::civ3::Tile(c, t.addr).has_river(c)) != 0) {
		::civ3::Tile(c, t.addr).set_terrain(c, static_cast<int32_t>(Tile::flood_plain));
		::civ3::Tile(c, t.addr).set_land_base(c, type);
	} else {
		::civ3::Tile(c, t.addr).set_terrain(c, type);
		if (type < Tile::flood_plain) {
			::civ3::Tile(c, t.addr).set_land_base(c, type);
		} else if (type < Tile::coast) {
			if (type == Tile::forest) {
				if (base_terrain_of(c, t) >= Tile::coast || base_terrain_of(c, t) == Tile::desert)
					::civ3::Tile(c, t.addr).set_land_base(c, static_cast<int32_t>(Tile::grassland));
			} else {
				const uint32_t base = type == Tile::flood_plain ? Tile::desert : Tile::grassland;
				::civ3::Tile(c, t.addr).set_land_base(c, static_cast<int32_t>(base));
			}
		} else {
			::civ3::Tile(c, t.addr).set_water_base(c, type);
		}
	}
	const Map map = *tile_rules_map(c);
	if (map && (x != -1 || y != -1)) map.tile_changed(c, x, y);
}

} // namespace base

bool has_city(Cpu& c, Tile t) { return static_cast<int16_t>(t.get_city(c)) != -1; }

bool has_units(Cpu& c, Tile t) { return static_cast<int32_t>(::civ3::Tile(c, t.addr).get_unit(c)) != -1; }

bool has_colony(Cpu& c, Tile t) {
	return t.get_building(c) != -1 && !t.has_airfield(c, 0) &&
	       !t.has_radar(c, 0) && !t.has_outpost(c, 0);
}

int32_t irrigation_bonus(Cpu& c, Tile t) {
	return terrain_value<&biq::Terrain::irrigation_bonus,
	                     &biq::Terrain::landmark_irrigation_bonus>(c, t);
}
int32_t movement_cost(Cpu& c, Tile t) {
	return terrain_value<&biq::Terrain::movement_cost,
	                     &biq::Terrain::landmark_movement_cost>(c, t);
}
int32_t defence_bonus(Cpu& c, Tile t) {
	return terrain_value<&biq::Terrain::defence_bonus,
	                     &biq::Terrain::landmark_defence_bonus>(c, t);
}
int32_t base_food(Cpu& c, Tile t) {
	return terrain_value<&biq::Terrain::food, &biq::Terrain::landmark_food>(c, t);
}
int32_t base_shields(Cpu& c, Tile t) {
	return terrain_value<&biq::Terrain::shields, &biq::Terrain::landmark_shields>(c, t);
}
int32_t mining_bonus(Cpu& c, Tile t) {
	return terrain_value<&biq::Terrain::mining_bonus, &biq::Terrain::landmark_mining_bonus>(c, t);
}
int32_t road_bonus(Cpu& c, Tile t) {
	return terrain_value<&biq::Terrain::road_bonus, &biq::Terrain::landmark_road_bonus>(c, t);
}

// The resource field read, not asked of the tile.
int32_t resource_visible_to(Cpu& c, Tile t, int32_t player) {
	if (t.resource() == -1) return -1;
	const civ3::Ptr<biq::Resource> goods = the_scenario(c).resources();
	const int32_t tech = goods[static_cast<uint32_t>(t.resource().get())].required_tech();
	if (!direct<civ3::players::has_tech>(c, civ3::the_players(c)[static_cast<uint32_t>(player)], tech)) return -1;
	return t.resource();
}

int32_t base_commerce(Cpu& c, Tile t) {
	return terrain_value<&biq::Terrain::commerce, &biq::Terrain::landmark_commerce>(c, t);
}

// The original indexes the players' unknown_1608 from the first player's,
// unchecked, and asks for the landmass before the city.
bool is_landmass_city(Cpu& c, Tile t, int32_t player) {
	if (!direct<has_city>(c, t)) return false;
	const int32_t land = t.get_landmass(c);
	const int32_t held = the_players(c)[static_cast<uint32_t>(player)].unknown_1608()[static_cast<uint32_t>(land)];
	return static_cast<int16_t>(t.get_city(c)) == held;
}

bool has_road_for(Cpu& c, Tile t, uint8_t player) {
	if (!t.has_road(c, 0)) return false;
	if (!player) return true;
	if (!static_cast<uint8_t>(::civ3::Tile(c, t.addr).get_territory(c))) return true;
	const uint8_t owner = static_cast<uint8_t>(::civ3::Tile(c, t.addr).get_territory(c));
	// The original indexes the players' at_war from the first player's.
	return !the_players(c)[player].is_at_war_with(owner);
}

} // namespace civ3::tile

CIV3_ADAPTER(tile_terrain_flags, civ3::tile::terrain_flags);
CIV3_ADAPTER(tile_set_land_base, civ3::tile::set_land_base);
CIV3_ADAPTER(tile_set_water_base, civ3::tile::set_water_base);
CIV3_ADAPTER(tile_set_terrain, civ3::tile::set_terrain);
CIV3_ADAPTER(tile_upgrade, civ3::tile::upgrade);
CIV3_ADAPTER(tile_has_airfield, civ3::tile::has_airfield);
CIV3_ADAPTER(tile_has_camp, civ3::tile::has_camp);
CIV3_ADAPTER(tile_is_chokepoint, civ3::tile::is_chokepoint);
CIV3_ADAPTER(tile_stage, civ3::tile::stage);
CIV3_ADAPTER(tile_in_stage, civ3::tile::in_stage);
CIV3_ADAPTER(tile_set_stage, civ3::tile::set_stage);
CIV3_ADAPTER(tile_is_pine_forest, civ3::tile::is_pine_forest);
CIV3_ADAPTER(tile_has_fortress, civ3::tile::has_fortress);
CIV3_ADAPTER(tile_has_barricade, civ3::tile::has_barricade);
CIV3_ADAPTER(tile_has_goody_hut, civ3::tile::has_goody_hut);
CIV3_ADAPTER(tile_is_hills_or_mountains, civ3::tile::is_hills_or_mountains);
CIV3_ADAPTER(tile_has_irrigation, civ3::tile::has_irrigation);
CIV3_ADAPTER(tile_has_mine, civ3::tile::has_mine);
CIV3_ADAPTER(tile_has_outpost, civ3::tile::has_outpost);
CIV3_ADAPTER(tile_has_pollution, civ3::tile::has_pollution);
CIV3_ADAPTER(tile_has_craters, civ3::tile::has_craters);
CIV3_ADAPTER(tile_has_pollution_or_craters, civ3::tile::has_pollution_or_craters);
CIV3_ADAPTER(tile_has_river, civ3::tile::has_river);
CIV3_ADAPTER(tile_has_building, civ3::tile::has_building);
CIV3_ADAPTER(tile_has_feature_16, civ3::tile::has_feature_16);
CIV3_ADAPTER(tile_has_feature_15, civ3::tile::has_feature_15);
CIV3_ADAPTER(tile_is_snowcapped, civ3::tile::is_snowcapped);
CIV3_ADAPTER(tile_is_landmark, civ3::tile::is_landmark);
CIV3_ADAPTER(tile_set_landmark, civ3::tile::set_landmark);
CIV3_ADAPTER(tile_has_feature_19, civ3::tile::has_feature_19);
CIV3_ADAPTER(tile_has_radar, civ3::tile::has_radar);
CIV3_ADAPTER(tile_has_victory_location, civ3::tile::has_victory_location);
CIV3_ADAPTER(tile_is_water, civ3::tile::is_water);
CIV3_ADAPTER(tile_get_unknown_24, civ3::tile::get_unknown_24);
CIV3_ADAPTER(tile_get_rivers, civ3::tile::get_rivers);
CIV3_ADAPTER(tile_get_territory, civ3::tile::get_territory);
CIV3_ADAPTER(tile_get_art, civ3::tile::get_art);
CIV3_ADAPTER(tile_get_features, civ3::tile::get_features);
CIV3_ADAPTER(tile_get_barbarian_tribe, civ3::tile::get_barbarian_tribe);
CIV3_ADAPTER(tile_get_city, civ3::tile::get_city);
CIV3_ADAPTER(tile_get_landmass, civ3::tile::get_landmass);
CIV3_ADAPTER(tile_get_building, civ3::tile::get_building);
CIV3_ADAPTER(tile_get_victory_location, civ3::tile::get_victory_location);
CIV3_ADAPTER(tile_base_terrain, civ3::tile::base_terrain);
CIV3_ADAPTER(tile_terrain_type, civ3::tile::terrain_type);
CIV3_ADAPTER(tile_clear_rivers, civ3::tile::clear_rivers);
CIV3_ADAPTER(tile_remove_river, civ3::tile::remove_river);
CIV3_ADAPTER(tile_set_art, civ3::tile::set_art);
CIV3_ADAPTER(tile_set_barbarian_tribe, civ3::tile::set_barbarian_tribe);
CIV3_ADAPTER(tile_set_city, civ3::tile::set_city);
CIV3_ADAPTER(tile_set_landmass, civ3::tile::set_landmass);
CIV3_ADAPTER(tile_set_unknown_24, civ3::tile::set_unknown_24);
CIV3_ADAPTER(tile_add_rivers, civ3::tile::add_rivers);
CIV3_ADAPTER(tile_set_building, civ3::tile::set_building);
CIV3_ADAPTER(tile_get_unknown_34, civ3::tile::get_unknown_34);
CIV3_ADAPTER(tile_set_unknown_34, civ3::tile::set_unknown_34);
CIV3_ADAPTER(tile_set_unit, civ3::tile::set_unit);
CIV3_ADAPTER(tile_set_territory, civ3::tile::set_territory);
CIV3_ADAPTER(tile_set_victory_location, civ3::tile::set_victory_location);
CIV3_ADAPTER(tile_has_improvement, civ3::tile::has_improvement);
CIV3_ADAPTER(tile_terrain_rule_70, civ3::tile::terrain_rule_70);
CIV3_ADAPTER(tile_terrain_rule_74, civ3::tile::terrain_rule_74);
CIV3_ADAPTER(tile_add_improvement, civ3::tile::add_improvement);
CIV3_ADAPTER(tile_remove_improvement, civ3::tile::remove_improvement);
CIV3_ADAPTER(tile_scalar_deleting_destructor, civ3::tile::scalar_deleting_destructor);
CIV3_ADAPTER(tile_io_delete, civ3::tile::io_delete);
CIV3_ADAPTER(tile_has_railroad, civ3::tile::has_railroad);
CIV3_ADAPTER(tile_has_road, civ3::tile::has_road);
CIV3_ADAPTER(tile_get_overlays, civ3::tile::get_overlays);
CIV3_ADAPTER(tile_city_owner, civ3::tile::city_owner);
CIV3_ADAPTER(tile_building_owner, civ3::tile::building_owner);
CIV3_ADAPTER(tile_set_terrain_at, civ3::tile::set_terrain_at);
CIV3_ADAPTER(tile_set_flags, civ3::tile::set_flags);
CIV3_ADAPTER(tile_clear_flags, civ3::tile::clear_flags);
CIV3_ADAPTER(tile_set_resource, civ3::tile::set_resource);
CIV3_ADAPTER(tile_base_scalar_deleting_destructor, civ3::tile::base::scalar_deleting_destructor);
CIV3_ADAPTER(tile_base_has_railroad, civ3::tile::base::has_railroad);
CIV3_ADAPTER(tile_base_has_road, civ3::tile::base::has_road);
CIV3_ADAPTER(tile_base_get_overlays, civ3::tile::base::get_overlays);
CIV3_ADAPTER(tile_base_clear_flags, civ3::tile::base::clear_flags);
CIV3_ADAPTER(tile_base_set_flags, civ3::tile::base::set_flags);
CIV3_ADAPTER(method_set_dword_at_8, civ3::tile::base::set_resource);
CIV3_ADAPTER(tile_base_destruct, civ3::tile::base::destruct);
CIV3_ADAPTER(tile_base_city_owner, civ3::tile::base::city_owner);
CIV3_ADAPTER(tile_base_building_owner, civ3::tile::base::building_owner);
CIV3_ADAPTER(tile_base_set_terrain_at, civ3::tile::base::set_terrain_at);
CIV3_ADAPTER(tile_has_city, civ3::tile::has_city);
CIV3_ADAPTER(tile_has_units, civ3::tile::has_units);
CIV3_ADAPTER(tile_mining_bonus, civ3::tile::mining_bonus);
CIV3_ADAPTER(tile_road_bonus, civ3::tile::road_bonus);
CIV3_ADAPTER(tile_resource_visible_to, civ3::tile::resource_visible_to);
CIV3_ADAPTER(tile_has_colony, civ3::tile::has_colony);
CIV3_ADAPTER(tile_irrigation_bonus, civ3::tile::irrigation_bonus);
CIV3_ADAPTER(tile_movement_cost, civ3::tile::movement_cost);
CIV3_ADAPTER(tile_defence_bonus, civ3::tile::defence_bonus);
CIV3_ADAPTER(tile_base_food, civ3::tile::base_food);
CIV3_ADAPTER(tile_base_shields, civ3::tile::base_shields);
CIV3_ADAPTER(tile_base_commerce, civ3::tile::base_commerce);
CIV3_ADAPTER(tile_is_landmass_city, civ3::tile::is_landmass_city);
CIV3_ADAPTER(tile_has_road_for, civ3::tile::has_road_for);
