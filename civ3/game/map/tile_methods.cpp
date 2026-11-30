// The tile's methods (civ3/include/civ3/game/tile.h): the vtable's slots of
// the tile and its base but their constructors, resets and records
// (civ3/game/tile.cpp), and the methods outside the vtable that the road
// methods and the path search call.

#include "civ3/guest/global.h"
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
#include "civ3/game/state.h"

namespace {

using civ3::Tile;
using civ3::TileBase;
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
bool overlay_bit(TileBase* t, uint32_t player, uint32_t bit) {
	return (t->get_overlays(player) & bit) != 0;
}
bool feature_bit(Tile* t, uint32_t bit) {
	return (t->get_features() & bit) != 0;
}
int32_t terrain_type_of(Tile* t) { return static_cast<int32_t>(t->terrain_type()); }
int32_t base_terrain_of(TileBase* t) { return static_cast<int32_t>(t->base_terrain()); }

void put_flags(Tile* t, Tile::Flags kind, uint32_t mask) {
	t->set_flags(static_cast<int32_t>(kind), mask, static_cast<int32_t>(nowhere), static_cast<int32_t>(nowhere));
}
void drop_flags(Tile* t, Tile::Flags kind, uint32_t mask) {
	t->clear_flags(static_cast<int32_t>(kind), mask, static_cast<int32_t>(nowhere), static_cast<int32_t>(nowhere));
}

// The trade network told of a road's change at (x, y) [guess: it updates
// the routes there].
void road_changed(int32_t x, int32_t y) {
	civ3::the_trade_net().road_changed(x, y);
}

// The city whose area the tile is in, recomputed, and its method 0x38.
void recompute_area(Tile* t) {
	civ3::City* city = civ3::find_city(&civ3::the_city_list(), t->city_area);
	if (!city) return;
	city->recompute_yields_and_happiness();
	city->assign_citizens(0);
}

civ3::biq::Terrain* terrains() { return civ3::the_scenario().terrains; }
civ3::biq::WorkerJob* worker_jobs() {
	return civ3::the_scenario().worker_jobs;
}

// The owner of the object with the id in a list of the colonies, airbases,
// radar towers or outposts, or -1.
int32_t building_owner_in(civ3::IdList* list, int16_t id) {
	civ3::MapBuilding* b = static_cast<civ3::MapBuilding*>(list->object(id));
	return b ? b->owner : -1;
}

// The tile's road and railroad: none where the owner of the city or colony
// on it lacks the tech of the worker job, else the base's method.
template <class BaseMethod>
bool owners_way(Tile* t, civ3::biq::WorkerJob::Job job, BaseMethod base_method) {
	int32_t owner = -1;
	bool owned = true;
	if (t->has_city())
		owner = static_cast<int32_t>(t->city_owner());
	else if (t->has_colony())
		owner = static_cast<int32_t>(t->building_owner());
	else
		owned = false;
	if (owned && owner != -1) {
		const int32_t tech = worker_jobs()[static_cast<uint32_t>(job)].required_tech;
		if (!civ3::player(static_cast<uint32_t>(owner))->has_tech(tech))
			return false;
	}
	return base_method();
}

// A value of the terrain's TERR record at `plain`, or for a landmark tile
// its landmark's at `landmark`; the original reads the landmark's through
// the record's getter.
template <auto plain, auto landmark> int32_t terrain_value(Tile* t) {
	const bool is_landmark = static_cast<uint8_t>(t->is_landmark()) != 0;
	civ3::biq::Terrain* rec = &terrains()[static_cast<uint32_t>(terrain_type_of(t))];
	return is_landmark ? rec->*landmark : rec->*plain;
}

// The TERR record of the terrain (terrain_rule_70 and 74), which the map's
// record lookup writes to a local whose address it gets, below which the
// calls are: the slot that the original's `push ecx` reserves, so `this`
// until the lookup writes it. The original reads the lookup's slot before it
// asks for the terrain.
civ3::biq::Terrain* terrain_record(Tile* t) {
	void* record_storage{};
	void*& record = record_storage;
	record = t;
	const auto lookup = civ3::tile_map()->capture_scenario_record();
	const int32_t type = t->terrain_type();
	lookup(*civ3::tile_map(), civ3::biq::Terrain::tag, type, &record);
	return static_cast<civ3::biq::Terrain*>(record);
}
int32_t or_base(Tile* t, int32_t type) { return type == Tile::any ? base_terrain_of(t) : type; }

} // namespace

uint32_t civ3::TileBase::terrain_flags() {
	Tile* t = static_cast<civ3::Tile*>(this);
	return t->flags[Tile::terrain];
}

void civ3::TileBase::set_land_base(int32_t type) {
	Tile* t = static_cast<civ3::Tile*>(this);
	drop_flags(t, Tile::terrain, base_bits);
	put_flags(t, Tile::terrain, type < Tile::flood_plain ? static_cast<uint32_t>(type) << base_shift : Tile::grassland << base_shift);
}

void civ3::TileBase::set_water_base(int32_t type) {
	Tile* t = static_cast<civ3::Tile*>(this);
	drop_flags(t, Tile::terrain, base_bits);
	const int32_t base = type < Tile::coast ? int32_t{Tile::coast} : type >= Tile::any ? int32_t{Tile::ocean} : type;
	put_flags(t, Tile::terrain, static_cast<uint32_t>(base) << base_shift);
}

void civ3::TileBase::set_terrain(int32_t type) {
	Tile* t = static_cast<civ3::Tile*>(this);
	drop_flags(t, Tile::terrain, type_bits);
	if (type == Tile::any) type = base_terrain_of(t);
	put_flags(t, Tile::terrain, static_cast<uint32_t>(type) << type_shift);
}

// The old format's terrain types are mapped in the order coast, volcano and
// marsh, each test of the type it has after the one before.
void civ3::TileBase::upgrade(bool old_format) {
	Tile* t = static_cast<civ3::Tile*>(this);
	const int8_t version = t->version;
	if (version < 5) t->unknown_34 = 0;
	if (old_format || version < 4) {
		const uint32_t old = t->old_flags;
		t->flags[Tile::overlays] = old & 0xE00000FF;
		t->flags[Tile::terrain] = old & 0x0000FF00;
		if (old_format) {
			t->flags[Tile::features] = old & 0x5FFF0000;
			if (terrain_type_of(t) == Tile::coast) {
				t->set_water_base(static_cast<int32_t>(Tile::ocean));
				t->set_terrain(static_cast<int32_t>(Tile::ocean));
			}
			if (terrain_type_of(t) == Tile::volcano) {
				t->set_water_base(static_cast<int32_t>(Tile::sea));
				t->set_terrain(static_cast<int32_t>(Tile::sea));
			}
			if (terrain_type_of(t) == Tile::marsh) {
				t->set_water_base(static_cast<int32_t>(Tile::grassland));
				t->set_terrain(static_cast<int32_t>(Tile::coast));
			}
		} else {
			t->flags[Tile::features] = old & 0x5FFF8000;
		}
	}
	t->version = Tile::current_version;
}

uint8_t civ3::TileBase::has_airfield(uint32_t player) {
	Tile* t = static_cast<civ3::Tile*>(this);
	return overlay_bit(t, player, Tile::airfield);
}

uint8_t civ3::TileBase::has_camp(uint32_t player) {
	Tile* t = static_cast<civ3::Tile*>(this);
	return overlay_bit(t, player, Tile::camp);
}

uint8_t civ3::TileBase::is_chokepoint() {
	Tile* t = static_cast<civ3::Tile*>(this);
	return feature_bit(t, 1u << 23);
}

int32_t civ3::Tile::stage() {
	Tile* t = this;
	const int8_t v = t->version;
	return v >= 2 && v <= 4 ? v : 0;
}

bool civ3::Tile::in_stage() {
	Tile* t = this;
	return t->version >= 2 && t->version <= 4;
}

void civ3::TileBase::set_stage(int32_t v) {
	Tile* t = static_cast<civ3::Tile*>(this);
	t->version = static_cast<int8_t>(v >= 2 && v <= 4 ? v : 0);
}

uint8_t civ3::TileBase::is_pine_forest() {
	Tile* t = static_cast<civ3::Tile*>(this);
	return terrain_type_of(t) == Tile::forest && feature_bit(t, pine_feature);
}

uint8_t civ3::TileBase::has_fortress(uint32_t player) {
	Tile* t = static_cast<civ3::Tile*>(this);
	return overlay_bit(t, player, Tile::fortress);
}

uint8_t civ3::TileBase::has_barricade(uint32_t player) {
	Tile* t = static_cast<civ3::Tile*>(this);
	return overlay_bit(t, player, Tile::barricade);
}

uint8_t civ3::TileBase::has_goody_hut(uint32_t player) {
	Tile* t = static_cast<civ3::Tile*>(this);
	return overlay_bit(t, player, Tile::goody_hut);
}

uint8_t civ3::TileBase::is_hills_or_mountains() {
	Tile* t = static_cast<civ3::Tile*>(this);
	return terrain_type_of(t) == Tile::hills || terrain_type_of(t) == Tile::mountains;
}

uint8_t civ3::TileBase::has_irrigation(uint32_t player) {
	Tile* t = static_cast<civ3::Tile*>(this);
	return overlay_bit(t, player, Tile::irrigation);
}

uint8_t civ3::TileBase::has_mine(uint32_t player) {
	Tile* t = static_cast<civ3::Tile*>(this);
	return overlay_bit(t, player, Tile::mine);
}

uint8_t civ3::TileBase::has_outpost(uint32_t player) {
	Tile* t = static_cast<civ3::Tile*>(this);
	return overlay_bit(t, player, Tile::outpost);
}

uint8_t civ3::TileBase::has_pollution(uint32_t player) {
	Tile* t = static_cast<civ3::Tile*>(this);
	return overlay_bit(t, player, Tile::pollution);
}

uint8_t civ3::TileBase::has_craters(uint32_t player) {
	Tile* t = static_cast<civ3::Tile*>(this);
	return overlay_bit(t, player, Tile::craters);
}

uint8_t civ3::TileBase::has_pollution_or_craters(uint32_t player) {
	Tile* t = static_cast<civ3::Tile*>(this);
	return t->has_pollution(player) || t->has_craters(player);
}

uint8_t civ3::TileBase::has_river() {
	Tile* t = static_cast<civ3::Tile*>(this);
	return static_cast<uint8_t>(t->get_rivers()) != 0;
}

uint8_t civ3::TileBase::has_building() {
	Tile* t = static_cast<civ3::Tile*>(this);
	return t->get_building() != -1;
}

uint8_t civ3::TileBase::has_feature_16() {
	Tile* t = static_cast<civ3::Tile*>(this);
	return feature_bit(t, 1u << 16);
}

uint8_t civ3::TileBase::has_feature_15() {
	Tile* t = static_cast<civ3::Tile*>(this);
	return feature_bit(t, 1u << 15);
}

uint8_t civ3::TileBase::is_snowcapped() {
	Tile* t = static_cast<civ3::Tile*>(this);
	return terrain_type_of(t) == Tile::mountains && feature_bit(t, snow_feature);
}

uint32_t civ3::TileBase::is_landmark() {
	Tile* t = static_cast<civ3::Tile*>(this);
	return feature_bit(t, landmark_feature);
}

void civ3::TileBase::set_landmark(bool on) {
	Tile* t = static_cast<civ3::Tile*>(this);
	const uint32_t features = t->flags[Tile::features];
	t->flags[Tile::features] = on ? features | landmark_feature : features & ~landmark_feature;
}

uint8_t civ3::TileBase::has_feature_19() {
	Tile* t = static_cast<civ3::Tile*>(this);
	return feature_bit(t, feature_19_bit);
}

uint8_t civ3::TileBase::has_radar(uint32_t player) {
	Tile* t = static_cast<civ3::Tile*>(this);
	return overlay_bit(t, player, Tile::radar);
}

uint8_t civ3::TileBase::has_victory_location() {
	Tile* t = static_cast<civ3::Tile*>(this);
	return t->get_victory_location() != -1;
}

uint8_t civ3::TileBase::is_water() {
	Tile* t = static_cast<civ3::Tile*>(this);
	return terrain_type_of(t) >= Tile::coast && terrain_type_of(t) < Tile::any;
}

int32_t civ3::TileBase::get_unknown_24() {
	Tile* t = static_cast<civ3::Tile*>(this);
	return t->unknown_24;
}

uint8_t civ3::TileBase::get_rivers() {
	Tile* t = static_cast<civ3::Tile*>(this);
	return t->rivers;
}

uint8_t civ3::TileBase::get_territory() {
	Tile* t = static_cast<civ3::Tile*>(this);
	return t->territory;
}

int32_t civ3::TileBase::get_art() {
	Tile* t = static_cast<civ3::Tile*>(this);
	return t->art;
}

uint32_t civ3::TileBase::get_features() {
	Tile* t = static_cast<civ3::Tile*>(this);
	return t->flags[Tile::features];
}

uint32_t civ3::TileBase::get_barbarian_tribe() {
	Tile* t = static_cast<civ3::Tile*>(this);
	return t->barbarian_tribe;
}

uint32_t civ3::TileBase::get_city() {
	Tile* t = static_cast<civ3::Tile*>(this);
	return t->city;
}

int16_t civ3::TileBase::get_landmass() {
	Tile* t = static_cast<civ3::Tile*>(this);
	return t->landmass;
}

int16_t civ3::TileBase::get_building() {
	Tile* t = static_cast<civ3::Tile*>(this);
	return t->building;
}

int16_t civ3::TileBase::get_victory_location() {
	Tile* t = static_cast<civ3::Tile*>(this);
	return t->victory_location;
}

int32_t civ3::TileBase::base_terrain() {
	Tile* t = static_cast<civ3::Tile*>(this);
	return static_cast<int32_t>(t->terrain_flags() >> base_shift & 0xF);
}

int32_t civ3::TileBase::terrain_type() {
	Tile* t = static_cast<civ3::Tile*>(this);
	return static_cast<int32_t>(t->terrain_flags() >> type_shift & 0xF);
}

void civ3::TileBase::clear_rivers(uint8_t mask) {
	Tile* t = static_cast<civ3::Tile*>(this);
	t->rivers = static_cast<uint8_t>(t->rivers & ~mask);
	if (!t->rivers) t->remove_river();
}

void civ3::TileBase::remove_river() {
	Tile* t = static_cast<civ3::Tile*>(this);
	t->rivers = 0;
	drop_flags(t, Tile::features, river_features);
	if (terrain_type_of(t) == Tile::flood_plain) t->set_terrain(static_cast<int32_t>(Tile::desert));
}

void civ3::TileBase::set_art(int32_t v) {
	Tile* t = static_cast<civ3::Tile*>(this);
	t->art = v;
}

void civ3::TileBase::set_barbarian_tribe(int16_t v) {
	Tile* t = static_cast<civ3::Tile*>(this);
	t->barbarian_tribe = v;
}

void civ3::TileBase::set_city(int16_t id) {
	Tile* t = static_cast<civ3::Tile*>(this);
	if (id != -1) t->unknown_24 = 0;
	t->city = id;
}

void civ3::TileBase::set_landmass(int16_t v) {
	Tile* t = static_cast<civ3::Tile*>(this);
	t->landmass = v;
}

void civ3::TileBase::set_unknown_24(int32_t v) {
	Tile* t = static_cast<civ3::Tile*>(this);
	t->unknown_24 = v;
}

void civ3::TileBase::add_rivers(uint8_t mask) {
	Tile* t = static_cast<civ3::Tile*>(this);
	t->rivers = static_cast<uint8_t>(t->rivers | mask);
	if (terrain_type_of(t) == Tile::desert) t->set_terrain(static_cast<int32_t>(Tile::flood_plain));
}

void civ3::TileBase::set_building(int16_t id) {
	Tile* t = static_cast<civ3::Tile*>(this);
	if (id != -1) t->unknown_24 = 0;
	t->building = id;
}

int32_t civ3::TileBase::get_unknown_34() {
	Tile* t = static_cast<civ3::Tile*>(this);
	return t->unknown_34;
}

void civ3::TileBase::set_unknown_34(int32_t v) {
	Tile* t = static_cast<civ3::Tile*>(this);
	t->unknown_34 = v;
}

void civ3::TileBase::set_unit(int32_t id) {
	Tile* t = static_cast<civ3::Tile*>(this);
	t->unit = id;
}

void civ3::TileBase::set_territory(uint8_t player) {
	Tile* t = static_cast<civ3::Tile*>(this);
	t->territory = player;
}

void civ3::TileBase::set_victory_location(int16_t v) {
	Tile* t = static_cast<civ3::Tile*>(this);
	t->victory_location = v;
}

// The original inlines has_colony for the colony, and returns the byte
// that the has_ methods it calls leave in al.
uint8_t civ3::Tile::has_improvement(uint32_t which) {
	Tile* t = this;
	switch (which) {
	case tile::river:
		return static_cast<uint8_t>(t->has_river()) != 0 ||
		       (t->get_features() & river_features) != 0;
	case tile::goody_hut: return t->has_goody_hut(0);
	case tile::camp: return t->has_camp(0);
	case tile::fortress: return t->has_fortress(0);
	case tile::irrigation: return t->has_irrigation(0);
	case tile::mine: return t->has_mine(0);
	case tile::railroad: return t->has_railroad(0);
	case tile::road: return t->has_road(0);
	case tile::pollution: return t->has_pollution(0);
	case tile::feature_19: return t->has_feature_19();
	case tile::colony:
		return t->get_building() != -1 && !t->has_airfield(0) &&
		       !t->has_radar(0) && !t->has_outpost(0);
	case tile::airfield: return t->has_airfield(0);
	case tile::radar: return t->has_radar(0);
	case tile::outpost: return t->has_outpost(0);
	case tile::barricade: return t->has_barricade(0);
	case tile::victory_location: return t->has_victory_location();
	case tile::unknown_24: return static_cast<uint32_t>(t->get_unknown_24()) != 0;
	case tile::craters: return t->has_craters(0);
	default: return 0;
	}
}

int32_t civ3::TileBase::terrain_rule_70() {
	Tile* t = static_cast<civ3::Tile*>(this);
	const int32_t job = terrain_record(t)->worker_job;
	if (job == -1) return -1;
	return or_base(t, tile_map()->jobs[job].changes_terrain);
}

int32_t civ3::TileBase::terrain_rule_74() {
	Tile* t = static_cast<civ3::Tile*>(this);
	return or_base(t, terrain_record(t)->pollution_effect);
}

void civ3::Tile::add_improvement(uint32_t which) {
	Tile* t = this;
	switch (which) {
	case tile::goody_hut: put_flags(t, Tile::overlays, Tile::goody_hut); break;
	case tile::camp:
		put_flags(t, Tile::overlays, Tile::camp);
		t->set_barbarian_tribe(static_cast<uint32_t>(camp_tribe));
		break;
	case tile::fortress: put_flags(t, Tile::overlays, Tile::fortress); break;
	case tile::irrigation: put_flags(t, Tile::overlays, Tile::irrigation); break;
	case tile::mine: put_flags(t, Tile::overlays, Tile::mine); break;
	case tile::railroad: put_flags(t, Tile::overlays, Tile::railroad); break;
	case tile::road: put_flags(t, Tile::overlays, Tile::road); break;
	case tile::pollution: put_flags(t, Tile::overlays, Tile::pollution); break;
	case tile::feature_19: put_flags(t, Tile::features, feature_19_bit); break;
	case tile::barricade: put_flags(t, Tile::overlays, Tile::barricade); break;
	case tile::unknown_24: t->set_unknown_24(1); break;
	case tile::craters: put_flags(t, Tile::overlays, Tile::craters); break;
	default: break;
	}
}

void civ3::Tile::remove_improvement(uint32_t which) {
	Tile* t = this;
	switch (which) {
	case tile::river: t->remove_river(); break;
	case tile::goody_hut: drop_flags(t, Tile::overlays, Tile::goody_hut); break;
	case tile::camp:
		drop_flags(t, Tile::overlays, Tile::camp);
		t->set_barbarian_tribe(-1);
		break;
	case tile::fortress: drop_flags(t, Tile::overlays, Tile::fortress); break;
	case tile::irrigation: drop_flags(t, Tile::overlays, Tile::irrigation); break;
	case tile::mine: drop_flags(t, Tile::overlays, Tile::mine); break;
	case tile::railroad: drop_flags(t, Tile::overlays, Tile::railroad); break;
	case tile::road: drop_flags(t, Tile::overlays, Tile::road); break;
	case tile::pollution: drop_flags(t, Tile::overlays, Tile::pollution); break;
	case tile::feature_19: drop_flags(t, Tile::features, feature_19_bit); break;
	case tile::colony: t->set_building(-1); break;
	case tile::airfield:
		t->set_building(-1);
		drop_flags(t, Tile::overlays, Tile::airfield);
		break;
	case tile::radar:
		t->set_building(-1);
		drop_flags(t, Tile::overlays, Tile::radar);
		break;
	case tile::outpost:
		t->set_building(-1);
		drop_flags(t, Tile::overlays, Tile::outpost);
		break;
	case tile::barricade: drop_flags(t, Tile::overlays, Tile::barricade); break;
	case tile::victory_location: t->set_victory_location(-1); break;
	case tile::unknown_24: t->set_unknown_24(0); break;
	case tile::craters: drop_flags(t, Tile::overlays, Tile::craters); break;
	default: break;
	}
}

civ3::Tile* civ3::Tile::scalar_deleting_destructor(uint32_t flags) {
	Tile* t = this;
	t->destruct();
	if (flags & 1) crt::operator_delete(t);
	return t;
}

civ3::DataIO* civ3::TileIO::delete_this(uint32_t flags) {
	civ3::DataIO* io = static_cast<civ3::DataIO*>(this);
	return static_cast<Tile*>(static_cast<TileIO*>(io))->scalar_deleting_destructor(flags);
}

uint8_t civ3::Tile::has_railroad(uint32_t player) {
	Tile* t = this;
	return owners_way(t, biq::WorkerJob::railroad, [&] { return t->TileBase::has_railroad(player); });
}

uint8_t civ3::Tile::has_road(uint32_t player) {
	Tile* t = this;
	return owners_way(t, biq::WorkerJob::road, [&] { return t->TileBase::has_road(player); });
}

// The player's bit is taken modulo 32, as `shl` takes it.
uint32_t civ3::Tile::get_overlays(uint32_t player) {
	Tile* t = this;
	const uint8_t p = static_cast<uint8_t>(player);
	const uint32_t seen = t->visible_by_recon | t->visible[2] | t->visible[1] | t->visible[0];
	if (p && !(seen & 1u << (p & 31))) return t->seen_overlays[p];
	return t->TileBase::get_overlays(p ? player : 0);
}

// get_city twice, and the city list's lookup inlined.
int32_t civ3::Tile::city_owner() {
	Tile* t = this;
	if (static_cast<int16_t>(t->get_city()) == -1) return -1;
	City* city = find_city(&the_city_list(), static_cast<int16_t>(t->get_city()));
	return city ? city->owner : -1;
}

// The list of the building's kind, by the first of its has_ methods that is
// true; has_colony asks them again.
int32_t civ3::Tile::building_owner() {
	Tile* t = this;
	if (!(static_cast<uint8_t>(t->has_building()) != 0)) return -1;
	const auto owner = [&](IdList* list) { return building_owner_in(list, t->get_building()); };
	if (t->has_airfield(0)) return owner(&the_airbase_list());
	if (t->has_radar(0)) return owner(&the_radar_tower_list());
	if (t->has_outpost(0)) return owner(&the_outpost_list());
	return t->has_colony() ? owner(&the_colony_list()) : -1;
}

// The tiles around (x, y) are those of neighbor_offset, wrapped once where
// the map wraps; the original keeps the offsets in its x and y argument
// slots, dy in x's and dx in y's, and reads the map's size each time.
void civ3::Tile::set_terrain_at(int32_t type, int32_t x, int32_t y) {
	Tile* t = this;
	int32_t x_slot_storage = x;
	int32_t y_slot_storage = y;
	t->TileBase::set_terrain_at(type, x, y);
	City* city = find_city(&the_city_list(), t->city_area);
	if (city) {
		city->recompute_yields_and_happiness();
		city->assign_citizens(0);
	}
	Map* m = &the_map();
	if (x < 0 || x >= m->width || y < 0 || y >= m->height) return;
	int32_t* const dx = &y_slot_storage, *dy = &x_slot_storage;
	for (int32_t n = 0; n < redrawn_tiles; ++n) {
		map::neighbor_offset(n, dx, dy);
		const int32_t width = m->width;
		const uint32_t wrap = m->wrap_flags;
		int32_t nx = (*dx) + x;
		if (wrap & Map::wraps_x) {
			if (nx < 0) nx += width;
			else if (nx >= width) nx -= width;
		}
		int32_t ny = (*dy) + y;
		const int32_t height = m->height;
		if (wrap & Map::wraps_y) {
			if (ny < 0) ny += height;
			else if (ny >= height) ny -= height;
		}
		if (nx >= 0 && nx < width && ny >= 0 && ny < height)
			m->refresh_tile(nx, ny);
	}
}

// A road added or removed for player 0 (kind 0, the road's or the
// railroad's bit) tells the trade network at (x, y); a change of the
// overlays that the yields count recomputes the city whose area the tile is
// in, and of pollution the city there or those around: the first stops
// working the tile once it is polluted, the second recompute when it is
// cleaned.
void civ3::Tile::set_flags(int32_t kind, uint32_t mask, int32_t x, int32_t y) {
	Tile* t = this;
	const bool road_added = kind == static_cast<int32_t>(Tile::overlays) && (mask & road_bits) &&
	                        !(t->get_overlays(0) & Tile::road);
	t->TileBase::set_flags(kind, mask, x, y);
	if (road_added && civ3::the_map().in_bounds(x, y)) road_changed(x, y);
	if (mask & yield_overlays) recompute_area(t);
	if (!(mask & Tile::pollution) || !civ3::the_map().in_bounds(x, y)) return;
	City* city = find_city(&the_city_list(), t->city_area);
	if (!city) return;
	city->recompute_yields_and_happiness();
	const uint32_t n = static_cast<uint32_t>(the_map().neighbor_index(city->x, city->y, x, y, static_cast<int32_t>(city_area_tiles)));
	city->stop_working_tile(static_cast<int32_t>(n));
	city->assign_citizens(0);
}

// The offsets of the tiles around (x, y) are kept in kind's argument slot
// (dx) and a local 4 below the entry esp (dy), and the calls are below them.
void civ3::Tile::clear_flags(int32_t kind, uint32_t mask, int32_t x, int32_t y) {
	Tile* t = this;
	int32_t kind_slot_storage = kind;
	const bool road_removed = kind == static_cast<int32_t>(Tile::overlays) && (mask & road_bits) &&
	                          (t->get_overlays(0) & Tile::road);
	t->TileBase::clear_flags(kind, mask, x, y);
	if (road_removed && civ3::the_map().in_bounds(x, y)) road_changed(x, y);
	if (mask & yield_overlays) recompute_area(t);
	if (!(mask & Tile::pollution) || !civ3::the_map().in_bounds(x, y)) return;
	int32_t dy_storage{};
	int32_t* const dx = &kind_slot_storage, *dy = &dy_storage;
	for (int32_t n = 1; n < city_area_tiles; ++n) {
		map::neighbor_offset(n, dx, dy);
		Map* m = &the_map();
		const uint32_t wrap = m->wrap_flags;
		const int32_t width = m->width;
		int32_t nx = static_cast<int32_t>(static_cast<uint32_t>((*dx)) + static_cast<uint32_t>(x));
		if (wrap & Map::wraps_x) {
			if (nx < 0) nx += width;
			else if (nx >= width) nx -= width;
		}
		int32_t ny = static_cast<int32_t>(static_cast<uint32_t>((*dy)) + static_cast<uint32_t>(y));
		const int32_t height = m->height;
		if (wrap & Map::wraps_y) {
			if (ny < 0) ny += height;
			else if (ny >= height) ny -= height;
		}
		if (nx < 0 || nx >= width || ny < 0 || ny >= height) continue;
		City* city = map::city_at(nx, ny);
		if (!city) continue;
		city->recompute_yields_and_happiness();
		city->assign_citizens(0);
	}
}

void civ3::Tile::set_resource(int32_t v) {
	Tile* t = this;
	t->TileBase::set_resource(v);
	recompute_area(t);
}

// The base's destructor (0x005e9890), which does nothing but restore its
// vtable.
void civ3::TileBase::destruct() {
}

civ3::Tile* civ3::TileBase::scalar_deleting_destructor(uint32_t flags) {
	TileBase* t = this;
	if (flags & 1) crt::operator_delete(t);
	return static_cast<civ3::Tile*>(t);
}

uint8_t civ3::TileBase::has_railroad(uint32_t player) {
	TileBase* t = this;
	return overlay_bit(t, player, Tile::railroad);
}

uint8_t civ3::TileBase::has_road(uint32_t player) {
	TileBase* t = this;
	return overlay_bit(t, player, Tile::road);
}

uint32_t civ3::TileBase::get_overlays(uint32_t) {
	TileBase* t = this;
	return t->flags[Tile::overlays];
}

void civ3::TileBase::clear_flags(int32_t kind, uint32_t mask, int32_t, int32_t) {
	TileBase* t = this;
	uint32_t& f = t->flags[kind];
	f = f & ~mask;
	if (kind == Tile::overlays && (mask & Tile::road)) f = f & ~Tile::railroad;
}

void civ3::TileBase::set_flags(int32_t kind, uint32_t mask, int32_t, int32_t) {
	TileBase* t = this;
	uint32_t& f = t->flags[kind];
	f = f | mask;
	if (kind != Tile::overlays) return;
	if (mask & Tile::railroad) f = f | Tile::road;
	if (mask & Tile::mine) f = f & ~Tile::irrigation;
	if (mask & Tile::irrigation) f = f & ~Tile::mine;
	if (mask & (Tile::fortress | Tile::barricade)) f = f & keeps_with_fort;
	if (mask & Tile::airfield) f = f & keeps_with_airfield;
	if (mask & Tile::radar) f = f & keeps_with_radar;
	if (mask & Tile::outpost) f = f & keeps_with_outpost;
	if (mask & Tile::camp) t->unknown_24 = 0;
	if (mask & Tile::goody_hut) t->unknown_24 = 0;
}

void civ3::TileBase::set_resource(int32_t v) {
	TileBase* t = this;
	t->resource = v;
}

int32_t civ3::TileBase::city_owner() {
	TileBase* t = this;
	t->get_city();
	return -1;
}

int32_t civ3::TileBase::building_owner() {
	TileBase* t = this;
	t->get_building();
	return -1;
}

// A desert with a river is a flood plain on a desert. Land types below a
// flood plain are their own base, a flood plain's is desert, a forest keeps
// a land base other than desert and the others are on grassland; water is
// on its own base.
void civ3::TileBase::set_terrain_at(int32_t type, int32_t x, int32_t y) {
	TileBase* t = this;
	if (type == Tile::desert && static_cast<uint8_t>(t->has_river()) != 0) {
		t->set_terrain(static_cast<int32_t>(Tile::flood_plain));
		t->set_land_base(type);
	} else {
		t->set_terrain(type);
		if (type < Tile::flood_plain) {
			t->set_land_base(type);
		} else if (type < Tile::coast) {
			if (type == Tile::forest) {
				if (base_terrain_of(t) >= Tile::coast || base_terrain_of(t) == Tile::desert)
					t->set_land_base(static_cast<int32_t>(Tile::grassland));
			} else {
				const uint32_t base = type == Tile::flood_plain ? Tile::desert : Tile::grassland;
				t->set_land_base(static_cast<int32_t>(base));
			}
		} else {
			t->set_water_base(type);
		}
	}
	Map* map = tile_map();
	if (map && (x != -1 || y != -1)) map->tile_changed(x, y);
}

bool civ3::Tile::has_city() {
	Tile* t = this;
	return static_cast<int16_t>(t->get_city()) != -1;
}

bool civ3::Tile::has_units() {
	Tile* t = this;
	return static_cast<int32_t>(t->get_unit()) != -1;
}

bool civ3::Tile::has_colony() {
	Tile* t = this;
	return t->get_building() != -1 && !t->has_airfield(0) &&
	       !t->has_radar(0) && !t->has_outpost(0);
}

int32_t civ3::Tile::irrigation_bonus() {
	Tile* t = this;
	return terrain_value<&biq::Terrain::irrigation_bonus,
	                     &biq::Terrain::landmark_irrigation_bonus>(t);
}

int32_t civ3::Tile::movement_cost() {
	Tile* t = this;
	return terrain_value<&biq::Terrain::movement_cost,
	                     &biq::Terrain::landmark_movement_cost>(t);
}

int32_t civ3::Tile::defence_bonus() {
	Tile* t = this;
	return terrain_value<&biq::Terrain::defence_bonus,
	                     &biq::Terrain::landmark_defence_bonus>(t);
}

int32_t civ3::Tile::base_food() {
	Tile* t = this;
	return terrain_value<&biq::Terrain::food, &biq::Terrain::landmark_food>(t);
}

int32_t civ3::Tile::base_shields() {
	Tile* t = this;
	return terrain_value<&biq::Terrain::shields, &biq::Terrain::landmark_shields>(t);
}

int32_t civ3::Tile::mining_bonus() {
	Tile* t = this;
	return terrain_value<&biq::Terrain::mining_bonus, &biq::Terrain::landmark_mining_bonus>(t);
}

int32_t civ3::Tile::road_bonus() {
	Tile* t = this;
	return terrain_value<&biq::Terrain::road_bonus, &biq::Terrain::landmark_road_bonus>(t);
}

// The resource field read, not asked of the tile.
int32_t civ3::Tile::resource_visible_to(int32_t player) {
	Tile* t = this;
	if (t->resource == -1) return -1;
	biq::Resource* goods = the_scenario().resources;
	const int32_t tech = goods[static_cast<uint32_t>(t->resource)].required_tech;
	if (!civ3::players::viewer_has_tech(player, tech)) return -1;
	return t->resource;
}

int32_t civ3::Tile::base_commerce() {
	Tile* t = this;
	return terrain_value<&biq::Terrain::commerce, &biq::Terrain::landmark_commerce>(t);
}

// The original indexes the players' unknown_1608 from the first player's,
// unchecked, and asks for the landmass before the city.
bool civ3::Tile::is_landmass_city(int32_t player) {
	Tile* t = this;
	if (!t->has_city()) return false;
	const int32_t land = t->get_landmass();
	const int32_t held = the_players()[player].unknown_1608[land];
	return static_cast<int16_t>(t->get_city()) == held;
}

bool civ3::Tile::has_road_for(uint8_t player) {
	Tile* t = this;
	if (!t->has_road(0)) return false;
	if (!player) return true;
	if (!static_cast<uint8_t>(t->get_territory())) return true;
	const uint8_t owner = static_cast<uint8_t>(t->get_territory());
	// The original indexes the players' at_war from the first player's.
	return !the_players()[player].is_at_war_with(owner);
}

