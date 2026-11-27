// What map generation places on the finished map, and the map's checks of a
// site: the resources, the
// goody huts and the start locations, and where a city, a barbarian camp
// and a goody hut may be.
//
// The steps seed a random generator of their own on the stack from the
// map's seed and draw from it
// in the original's order. The generators, the records that the map's
// lookup (slot 0x8c) writes and the offsets that neighbor_offset gives stay
// at the original's places, at or below the entry esp (the checks' in the
// arguments' slots, as the original's), and the calls go below them.

#include "civ3/game/biq/native/terrain.h"
#include "civ3/engine/native/text_helpers.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/map_placement.h"
#include "civ3/game/random.h"
#include "civ3/game/tile.h"
#include "civ3/guest/override.h"

#include <algorithm>

namespace {

using civ3::Continent;
using civ3::Field;
using civ3::Map;
using civ3::Random;
using civ3::Tile;
using civ3::gaddr;
using rc::Cpu;
namespace biq = civ3::biq;
namespace map = civ3::map;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
// The absolute value by the sign's mask, which leaves INT32_MIN as it is.
int32_t magnitude(int32_t v) { return minus(v ^ (v >> 31), v >> 31); }
// A signed halving towards zero (cdq, sub, sar).
int32_t half_of(int32_t v) { return static_cast<int32_t>(u32(v) - u32(v >> 31)) >> 1; }

// The tiles' methods that the checks ask, through the tile's vtable.
int32_t landmass_of(Cpu& c, uint32_t depth, Tile t) {
	return static_cast<int16_t>(t.get_landmass_at(c, depth));
}
int32_t resource_of(Cpu& c, uint32_t depth, Tile t) {
	return static_cast<int32_t>(t.get_resource_at(c, depth));
}
// tile_has_units: a unit's id on it.
bool has_units(Cpu& c, uint32_t depth, Tile t) {
	return static_cast<int32_t>(t.get_unit_at(c, depth)) != -1;
}
void give_resource(Cpu& c, uint32_t depth, Tile t, int32_t good) {
	t.set_resource_at(c, depth, good);
}
Tile tile_at_xy(Cpu& c, uint32_t depth, Map map, int32_t x, int32_t y) {
	return civ3::direct_at<map::tile_xy>(c, depth, map, x, y);
}
Tile tile_by_index(Cpu& c, uint32_t depth, Map map, int32_t index) {
	return civ3::direct_at<map::tile_unchecked>(c, depth, map, index);
}
// The landmass of an index, as the map's slot 0x84 gives it.
Continent continent(Map map, int32_t index) { return map.continents()[u32(index)]; }

// The map's lookup of the scenario's records (slot 0x8c): the record of an
// index, written to `out`, or for -1 the section's count.
// A local of the original's that a lookup writes a record's address to.
using RecordSlot = civ3::proxy_t<gaddr<void>>;
// A struct's member, so that the call's lookup does not take the slot's
// type's namespaces, which a pointer field's of void cannot give.
struct Records {
	template <class R> static R get(Cpu& c, uint32_t depth, Map map, uint32_t tag, int32_t index, const RecordSlot& out) {
		map.scenario_record_at(c, depth, tag, index, out.ptr());
		return R(c, out.get().as<R>());
	}
};
int32_t record_count(Cpu& c, uint32_t depth, Map map, uint32_t tag) {
	return static_cast<int32_t>(map.scenario_record_at(c, depth, tag, static_cast<int32_t>(~0u), nullptr));
}

int32_t draw(Cpu& c, uint32_t depth, Random rng, uint32_t limit) {
	return civ3::direct_at<civ3::random::draw>(c, depth, rng, limit) & 0xffff;
}

// A tile's place by its index: rows of width / 2 tiles, whose x are even in
// even rows and odd in odd ones (idiv).
struct Place {
	int32_t x, y;
};
Place place_of(Cpu& c, Map map, uint32_t index, const char* fn) {
	const int32_t half = map.width() >> 1;
	if (half == 0) civ3::divide_error(c, fn);
	const int32_t i = static_cast<int32_t>(index & 0xffff);
	const int32_t y = i / half;
	return {plus(static_cast<int32_t>(u32(y) & 1), times(i % half, 2)), y};
}

// The place (x + dx, y + dy), wrapped once where the map wraps that way, and
// whether it is on the map; the original inlines it.
bool neighbor(Map map, int32_t x, int32_t y, int32_t dx, int32_t dy, Place& to) {
	const uint32_t wraps = map.wrap_flags();
	int32_t nx = plus(x, dx), ny = plus(y, dy);
	if (wraps & Map::wraps_x) {
		const int32_t width = map.width();
		if (nx < 0) nx = plus(width, nx);
		else if (nx >= width) nx = minus(nx, width);
	}
	if (wraps & Map::wraps_y) {
		const int32_t height = map.height();
		if (ny < 0) ny = plus(height, ny);
		else if (ny >= height) ny = minus(ny, height);
	}
	to = {nx, ny};
	return nx >= 0 && nx < map.width() && ny >= 0 && ny < map.height();
}
// x wrapped once where the map wraps east to west, inline as the original
// has it.
int32_t wrap_x_once(Map map, int32_t x) {
	if (!(map.wrap_flags() & Map::wraps_x)) return x;
	return x < 0 ? plus(map.width(), x) : x >= map.width() ? minus(x, map.width()) : x;
}
bool on_map(Map map, int32_t x, int32_t y) { return x >= 0 && x < map.width() && y >= 0 && y < map.height(); }

// The offset of the n-th tile around one (neighbor_offset), through the
// dwords at dx and dy, which it writes.
Place offset_of(Cpu& c, uint32_t depth, int32_t n, gaddr<int32_t> dx, gaddr<int32_t> dy) {
	civ3::direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
	return {civ3::deref(c, dx).get(), civ3::deref(c, dy).get()};
}

// The tiles' indices in a block of dwords, shuffled: each in turn swapped
// with one drawn from it to the last.
void shuffle(Cpu& c, uint32_t depth, Map map, Random rng, gaddr<uint32_t> order) {
	for (uint32_t i = 0; i < map.tile_count(); ++i) civ3::elements(c, order)[i] = i;
	for (uint32_t i = 0; i < map.tile_count(); ++i) {
		const uint32_t j = u32(draw(c, depth, rng, map.tile_count() - i)) + i;
		if (j == i) continue;
		swap(civ3::elements(c, order)[i], civ3::elements(c, order)[j]);
	}
}

// The start locations: the map's 32 dwords from 0x16c, read and written by
// address, as the original indexes them past the 32 for a civ_count above
// 31.
Field<int32_t> start_location(const Map& map, int32_t slot) {
	return map.start_locations()[u32(slot)];
}

constexpr uint32_t good_tag = biq::Resource::tag, terrain_tag = biq::Terrain::tag;
// The features' bit of a start location, which the checks refuse a site of.
constexpr uint32_t feature_start = 1u << 19;
// The TERR records from this one on (water) count five times in a
// resource's share of the terrains.
constexpr int32_t water_terrains = 11;
// The landmasses a camp, a start location and a coastal start want: 75
// tiles, or 37 in the passes from the third; a sea of more than 20.
constexpr int32_t camp_landmass = 75, start_landmass = 75, small_start_landmass = 37, coastal_sea = 20;

} // namespace

namespace civ3::map {

// The TERR record is in the y argument's slot and the neighbours' offsets
// in the x argument's slot (dx) and 4 below the entry esp (dy), in slots of
// their own (the original keeps the record in x's slot and the offsets 8
// and 4 below): the slots are the function's, which its `ret` pops.
int32_t city_site_blocked(Cpu& c, Map map, int32_t x, int32_t y, int32_t player, bool check_city) {
	civ3::storage_t<gaddr<void>> terrain_at_storage{};
	int32_t x_slot_storage = x;
	constexpr uint32_t depth = 4;
	RecordSlot terrain_at = civ3::local_view<gaddr<void>>(terrain_at_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(x_slot_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	const Tile here = tile_at_xy(c, depth, map, x, y);
	if (check_city && direct_at<tile::has_city>(c, depth, here)) return site_taken;
	if (here.has_building_at(c, depth) &&
	    static_cast<int32_t>(here.building_owner_at(c, depth)) != player)
		return site_taken;
	if (here.has_camp_at(c, depth, 0)) return site_taken;
	const int32_t terrain = static_cast<int32_t>(here.terrain_type_at(c, depth));
	const biq::Terrain rule = Records::get<biq::Terrain>(c, depth, map, terrain_tag, terrain, terrain_at);
	if (!rule.allow_cities()) return here.is_water_at(c, depth) ? site_water : site_terrain;
	for (int32_t n = 1; n < 9; ++n) {
		const Place d = offset_of(c, depth, n, dx, dy);
		Place q;
		if (neighbor(map, x, y, d.x, d.y, q) && direct_at<tile::has_city>(c, depth, tile_at_xy(c, depth, map, q.x, q.y)))
			return site_next_to_city;
	}
	return site_open;
}

// The reaches are of the map's size, k = (width + height) / 2: no territory
// within (2 min(k / 100, 4) + 3)^2 tiles (the tile itself among them),
// no camp within (2 min(k / 25, 4) + 5)^2, each division towards zero.
bool camp_site_ok(Cpu& c, Map map, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0xc;
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	const Tile here = tile_at_xy(c, depth, map, x, y);
	if (here.is_water_at(c, depth) || here.has_goody_hut_at(c, depth, 0) ||
	    here.has_feature_19_at(c, depth) || direct_at<tile::has_city>(c, depth, here) ||
	    direct_at<tile::has_colony>(c, depth, here) || has_units(c, depth, here))
		return false;
	if (continent(map, landmass_of(c, depth, here)).tile_count() < camp_landmass) return false;
	const int32_t k = half_of(plus(map.width(), map.height()));
	const int32_t near = std::min(k / 100, 4) * 2 + 3, far = std::min(k / 25, 4) * 2 + 5;
	const int32_t territory_reach = times(near, near), camp_reach = times(far, far);
	for (int32_t n = 0; n < camp_reach; ++n) {
		const Place d = offset_of(c, depth, n, dx, dy);
		Place q;
		if (!neighbor(map, x, y, d.x, d.y, q)) continue;
		if (n < territory_reach &&
		    static_cast<uint8_t>(tile_at_xy(c, depth, map, q.x, q.y).get_territory_at(c, depth)))
			return false;
		if (tile_at_xy(c, depth, map, q.x, q.y).has_camp_at(c, depth, 0)) return false;
	}
	return true;
}

// The original keeps dx in the x argument's slot and dy 4 below the entry
// esp.
bool hut_site_ok(Cpu& c, Map map, int32_t x, int32_t y) {
	int32_t x_slot_storage = x;
	constexpr uint32_t depth = 4;
	civ3::storage_t<int32_t> dy_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(x_slot_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	const Tile here = tile_at_xy(c, depth, map, x, y);
	if (here.is_water_at(c, depth) || here.has_feature_19_at(c, depth) ||
	    here.has_camp_at(c, depth, 0) || direct_at<tile::has_city>(c, depth, here) ||
	    direct_at<tile::has_colony>(c, depth, here) || has_units(c, depth, here) || resource_of(c, depth, here) != -1)
		return false;
	for (int32_t n = 0; n < 49; ++n) {
		const Place d = offset_of(c, depth, n, dx, dy);
		Place q;
		if (neighbor(map, x, y, d.x, d.y, q) && tile_at_xy(c, depth, map, q.x, q.y).has_goody_hut_at(c, depth, 0))
			return false;
	}
	return true;
}

// Its locals at the original's places: the GOOD record (its own and
// another's) and the TERR record the lookup writes, the offsets, and the
// flag of a site ruled out, a byte in the `early` argument's slot, which the
// function's `ret` pops.
bool resource_site_ok(Cpu& c, Map map, int32_t x, int32_t y, int32_t good, uint8_t early) {
	civ3::storage_t<uint8_t> result_storage{};
	uint8_t early_slot_storage = early;
	constexpr uint32_t outer = 0x2c, depth = 0x30;
	civ3::storage_t<gaddr<void>> good_at_storage{};
	RecordSlot good_at = civ3::local_view<gaddr<void>>(good_at_storage);
	civ3::storage_t<gaddr<void>> terrain_at_storage{};
	RecordSlot terrain_at = civ3::local_view<gaddr<void>>(terrain_at_storage);
	civ3::storage_t<gaddr<void>> other_at_storage{};
	RecordSlot other_at = civ3::local_view<gaddr<void>>(other_at_storage);
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	civ3::storage_t<int32_t> landmass_storage{};
	civ3::storage_t<int32_t> reach_storage{};
	civ3::Local<int32_t> reach = civ3::local_view<int32_t>(reach_storage), landmass = civ3::local_view<int32_t>(landmass_storage);
	civ3::Local<uint8_t> result = civ3::local_view<uint8_t>(result_storage), ruled_out = civ3::local_view<uint8_t>(early_slot_storage);
	const auto resource = [&](uint32_t depth_, int32_t index, const RecordSlot& slot) {
		return Records::get<biq::Resource>(c, depth_, map, good_tag, index, slot);
	};
	landmass = landmass_of(c, outer, tile_at_xy(c, outer, map, x, y));
	const biq::Resource rule = resource(outer, good, good_at);
	if (direct_at<biq::resource::is_luxury>(c, outer, rule)) {
		const Continent land = map.continent_at(c, outer, landmass);
		if (land.tile_count() < (early ? start_landmass : small_start_landmass)) return false;
	}
	result = 0;
	const int32_t terrain = static_cast<int32_t>(tile_at_xy(c, depth, map, x, y).terrain_type_at(c, depth));
	const biq::Terrain ground = Records::get<biq::Terrain>(c, depth, map, terrain_tag, terrain, terrain_at);
	if (!direct_at<biq::terrain::has_resource_bits>(c, depth, ground))
		direct_at<game::terrain_set_resource_count>(c, depth, ground, record_count(c, depth + 4, map, good_tag), true);
	if (!(ground.resource_bits()[u32(good >> 3)] & (1u << (good & 7)))) return result;
	if (resource_of(c, depth, tile_at_xy(c, depth, map, x, y)) != -1) return result;
	if (tile_at_xy(c, depth, map, x, y).has_feature_16_at(c, depth)) return result;
	if (direct_at<biq::resource::is_tradable>(c, depth, rule)) {
		const int32_t k = std::min(half_of(plus(map.width(), map.height())) / 50, 4) * 2 + 5;
		reach = times(k, k);
	} else {
		reach = 9;
	}
	ruled_out = 0;
	for (int32_t n = 1; n < reach; ++n) {
		const Place d = offset_of(c, depth, n, dx, dy);
		Place q;
		if (neighbor(map, x, y, d.x, d.y, q) && landmass_of(c, depth, tile_at_xy(c, depth, map, q.x, q.y)) == landmass) {
			const int32_t there = resource_of(c, depth, tile_at_xy(c, depth, map, q.x, q.y));
			if (there != -1) {
				if (n < 9) {
					ruled_out = there != good || direct_at<biq::resource::is_strategic>(c, depth, rule);
				} else if (direct_at<biq::resource::is_strategic>(c, depth, rule)) {
					ruled_out = there == good;
				} else if (there != good) {
					ruled_out = direct_at<biq::resource::is_luxury>(c, depth, resource(depth, there, other_at));
				}
			}
		}
		if (ruled_out) return result;
	}
	result = 1;
	if (!tile_at_xy(c, depth, map, x, y).is_water_at(c, depth)) return result;
	// On water, land among the 20 tiles around.
	bool all_water = true;
	for (int32_t n = 1; n < 21 && all_water; ++n) {
		const Place d = offset_of(c, depth, n, dx, dy);
		Place q;
		if (neighbor(map, x, y, d.x, d.y, q) && !tile_at_xy(c, depth, map, q.x, q.y).is_water_at(c, depth))
			all_water = false;
	}
	result = all_water ? 0 : 1;
	return result;
}

namespace {

// The resources' step, its locals at the original's places: the generator, the
// GOOD and TERR records the lookup writes, and the offsets of a cluster's
// tile and of the tiles around that.
struct Resources {
	static constexpr uint32_t depth = 0x3c;
	Cpu& c;
	const Map map;
	civ3::storage_t<Random> rng_storage{};
	civ3::storage_t<gaddr<void>> good_at_storage{};
	civ3::storage_t<gaddr<void>> terrain_at_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	civ3::storage_t<int32_t> dx_value{};
	civ3::storage_t<int32_t> dx_value_2{};
	civ3::storage_t<int32_t> dx_value_3{};
	const Random rng = civ3::local_view<Random>(rng_storage);
	RecordSlot good_at = civ3::local_view<gaddr<void>>(good_at_storage);
	RecordSlot terrain_at = civ3::local_view<gaddr<void>>(terrain_at_storage);
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dx_value).ptr(), dx2 = civ3::local_view<int32_t>(dx_value_2).ptr(), dy2 = civ3::local_view<int32_t>(dx_value_3).ptr();
	gaddr<uint32_t> order = nullptr;
	// The resources placed, of every kind.
	int32_t total = 0;

	// The terrains that the resource may be on, five for each of water.
	int32_t share(int32_t good) {
		const int32_t terrains = record_count(c, depth, map, terrain_tag);
		int32_t n = 0;
		for (int32_t t = 0; t < terrains; ++t) {
			terrain_at = 0;
			const biq::Terrain rule = Records::get<biq::Terrain>(c, depth, map, terrain_tag, t, terrain_at);
			if (!rule) continue;
			if (!(rule.resource_bits()[u32(good >> 3)] & (1u << (good & 7)))) continue;
			++n;
			if (t >= water_terrains) n += 4;
		}
		return n;
	}
	// The resource's count on the map: its appearance ratio (50 to 100
	// drawn for 0) of the map's civ_count, in percent; halved for a share
	// of 1 or less, three quarters for 2 or 3 (the x87's product,
	// truncated), at least 1, or 2 for a share of 4 and more.
	int32_t count(biq::Resource r, int32_t good, int32_t& n) {
		int32_t ratio = r.appearance_ratio();
		if (ratio == 0) {
			const int32_t a = draw(c, depth, rng, 26);
			ratio = a + draw(c, depth, rng, 26) + 50;
		}
		int32_t k = times(map.civ_count(), ratio) / 100;
		n = share(good);
		if (n == 0) return k;
		int32_t least = 1;
		if (n < 4) {
			k = civ3::ftol(static_cast<double>(k) * (n < 2 ? 0.5 : 0.75));
		} else {
			least = 2;
		}
		return least > k ? least : k;
	}
	Place at(uint32_t i) { return place_of(c, map, civ3::elements(c, order)[i].get(), "map_place_resources"); }
	bool accepts(int32_t x, int32_t y, int32_t good, bool early) {
		return static_cast<uint8_t>(map.resource_site_ok_at(c, depth, u32(x) & 0xffff, u32(y) & 0xffff, u32(good), early ? 1u : 0u)) != 0;
	}
	void put(int32_t x, int32_t y, int32_t good) {
		give_resource(c, depth, tile_at_xy(c, depth, map, x, y), good);
		++map.resource_counts()[u32(good)];
		++total;
	}
	// The first tile in the shuffled order from the first that `wants`, its
	// place in `p` and its position after it in `i`; false where none does.
	template <class F> bool scan(Place& p, int32_t& i, F&& wants) {
		for (i = 0;;) {
			p = at(u32(i));
			++i;
			if (wants(p)) return true;
			if (i >= int32_t{map.tile_count()}) return false;
		}
	}

	// A luxury: its first tile on any landmass, the rest of its rounds on
	// that one, each round's first tile from the start of the order (the
	// first two thirds of the order "early" to the site check), and around
	// it, while a draw of 2 gives 0, the first of the 8 neighbours with
	// fewer than 3 of the luxury around it that the check accepts. A round
	// that finds no tile counts as one.
	void luxury(int32_t good, int32_t count, gaddr<int32_t> landmasses) {
		Field<int32_t> home = civ3::elements(c, landmasses)[u32(good)];
		const int32_t early_end = static_cast<int32_t>((map.tile_count() & 0xffff) << 1) / 3;
		int32_t placed = 0;
		do {
			Place p;
			int32_t i;
			const bool found = scan(p, i, [&](const Place& q) {
				const int32_t want = home;
				return (want == -1 || want == landmass_of(c, depth, tile_at_xy(c, depth, map, q.x, q.y))) &&
				       accepts(q.x, q.y, good, i < early_end);
			});
			if (found) {
				home = landmass_of(c, depth, tile_at_xy(c, depth, map, p.x, p.y));
				put(p.x, p.y, good);
				const int32_t cx = static_cast<int32_t>(u32(p.x) & 0xffff), cy = static_cast<int32_t>(u32(p.y) & 0xffff);
				while (placed < count && draw(c, depth, rng, 2) == 0) {
					for (int32_t k = 1; k < 9; ++k) {
						const Place d = offset_of(c, depth, k, dx, dy);
						Place q;
						if (!neighbor(map, cx, cy, d.x, d.y, q)) continue;
						int32_t same = 0;
						for (int32_t j = 1; j < 9; ++j) {
							const Place e = offset_of(c, depth, j, dx2, dy2);
							const int32_t rx = wrap_x_once(map, plus(e.x, q.x));
							const int32_t ry = direct_at<map::wrap_y>(c, depth, map, plus(e.y, q.y));
							if (on_map(map, rx, ry) && resource_of(c, depth, tile_at_xy(c, depth, map, rx, ry)) == good)
								++same;
						}
						if (same >= 3 || !static_cast<uint8_t>(map.resource_site_ok_at(c, depth, u32(q.x), u32(q.y), u32(good), i < early_end ? 1u : 0u)))
							continue;
						put(q.x, q.y, good);
						++placed;
						break;
					}
				}
			}
			++placed;
		} while (placed < count);
	}
	// A strategic resource: `count` rounds, each the first tile in the
	// order that the check accepts.
	void strategic(int32_t good, int32_t count) {
		for (int32_t left = count; left != 0; --left) {
			Place p;
			int32_t i;
			if (scan(p, i, [&](const Place& q) { return accepts(q.x, q.y, good, true); })) put(p.x, p.y, good);
		}
	}
	// A bonus resource: where a draw of 6 (a share of 1 or less), 4 (2 or 3)
	// or 2 gives 0 or 1, the first tile in the order that the check accepts.
	void bonus(int32_t good) {
		const int32_t n = share(good);
		if (n == 0) return;
		if (draw(c, depth, rng, n < 2 ? 6 : n < 4 ? 4 : 2) > 1) return;
		Place p;
		int32_t i;
		if (scan(p, i, [&](const Place& q) { return accepts(q.x, q.y, good, true); })) put(p.x, p.y, good);
	}
};

} // namespace

// The GOOD records' landmasses (the luxuries') are freed even where there
// are no GOOD records, which the original never allocated: then it frees
// what its local holds, which nothing set (what earlier code left at 0x2c
// below the entry esp), and so is read where the original has it.
void place_resources(Cpu& c, Map map, int32_t multiplier) {
	Resources r{c, map};
	constexpr uint32_t depth = Resources::depth;
	const int32_t goods = record_count(c, depth, map, good_tag);
	civ3::storage_t<gaddr<int32_t>> landmasses_storage{};
	gaddr<int32_t> landmasses = civ3::local_view<gaddr<int32_t>>(landmasses_storage).get();
	if (goods > 0) {
		landmasses = direct_at<crt::operator_new>(c, depth, u32(goods) * 4).as<int32_t>();
		for (int32_t g = 0; g < goods; ++g) civ3::elements(c, landmasses)[u32(g)] = static_cast<int32_t>(~0u);
	}
	r.order = direct_at<crt::operator_new>(c, depth, uint32_t{map.tile_count()} * 4).as<uint32_t>();
	r.rng.state() = times(plus(map.seed(), 0x180e3), multiplier);
	shuffle(c, depth, map, r.rng, r.order);
	for (int32_t g = 0; g < goods; ++g) map.resource_counts()[u32(g)] = 0;

	const auto resource = [&](int32_t g) { return Records::get<biq::Resource>(c, depth, map, good_tag, g, r.good_at); };
	for (int32_t g = 0; g < goods; ++g) {
		const biq::Resource rec = resource(g);
		if (rec.type() != biq::Resource::luxury) continue;
		int32_t share;
		const int32_t count = r.count(rec, g, share);
		if (share != 0 && count > 0) r.luxury(g, count, landmasses);
	}
	map.progress_at(c, depth);
	// The count starts again with the strategic resources: the bonus
	// resources' rounds end at one per 32 tiles of the two kinds after the
	// luxuries.
	r.total = 0;
	for (int32_t g = 0; g < goods; ++g) {
		const biq::Resource rec = resource(g);
		if (rec.type() != biq::Resource::strategic) continue;
		int32_t share;
		const int32_t count = r.count(rec, g, share);
		if (share != 0 && count > 0) r.strategic(g, count);
	}
	map.progress_at(c, depth);
	if (goods > 0) {
		int32_t before;
		do {
			before = r.total;
			for (int32_t g = 0; g < goods; ++g) {
				const int32_t type = resource(g).type();
				if (type != biq::Resource::luxury && type != biq::Resource::strategic) r.bonus(g);
			}
		} while (r.total != before && r.total < int32_t{map.tile_count() >> 5});
	}
	map.progress_at(c, depth);
	direct_at<crt::operator_delete>(c, depth, landmasses);
	direct_at<crt::operator_delete>(c, depth, r.order);
}

// The generator is at 4 below the entry esp (8 in the original's frame).
void place_huts(Cpu& c, Map map, int32_t multiplier) {
	constexpr uint32_t depth = 4;
	civ3::storage_t<Random> rng_storage{};
	const Random rng = civ3::local_view<Random>(rng_storage);
	rng.state() = times(plus(map.seed(), 0x8ace), multiplier);
	if (map.world().barbarian_activity() == -1) return;
	for (int32_t i = 0; i < int32_t{map.tile_count() >> 5}; ++i) {
		const uint32_t index = u32(draw(c, depth, rng, map.tile_count()));
		const Place p = place_of(c, map, index, "map_place_huts");
		if (!static_cast<uint8_t>(
		        map.hut_site_ok_at(c, depth, u32(p.x) & 0xffff, u32(p.y) & 0xffff)))
			continue;
		tile_by_index(c, depth, map, static_cast<int32_t>(index)).set_flags_at(c, depth, static_cast<int32_t>(Tile::overlays), Tile::goody_hut, static_cast<int32_t>(~0u), static_cast<int32_t>(~0u));
	}
}

namespace {

// How far apart two places are as the start locations measure it, by their
// coordinates' low words: the larger of the distances across and down (the
// short way round where the map wraps) less half of half their sum less the
// smaller, plus one, each half towards zero.
int32_t start_distance(Map map, int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
	const auto across = [](int32_t a, int32_t b, bool wraps, int32_t size) {
		int32_t d = magnitude(minus(a & 0xffff, b & 0xffff));
		if (wraps && d > half_of(size)) d = minus(size, d);
		return magnitude(d);
	};
	const uint32_t wraps = map.wrap_flags();
	const int32_t dx = across(x1, x2, wraps & Map::wraps_x, map.width());
	const int32_t dy = across(y1, y2, wraps & Map::wraps_y, map.height());
	const int32_t big = dx > dy ? dx : dy, small = dx < dy ? dx : dy;
	return minus(big, half_of(plus(minus(half_of(plus(dy, dx)), small), 1)));
}

} // namespace

// The passes ask less of a site from pass 1 on: the luxuries' balance
// (each landmass as many starts as the luxuries whose first tile it holds,
// until there are more starts than luxuries) from pass 1; a landmass of 75
// tiles, of 37 from pass 2 and any from 5; the distance from the starts on
// its landmass, more than the map's civ_distance, half of it from pass 3
// and none from 6; a sea beside the first `coastal` placed until pass 4;
// and a site's value above 0 until pass 7. The tiles on the first and last
// rows are never sites. The generator and the GOOD record are 0x44 and 8
// below the entry esp.
void place_start_locations(Cpu& c, Map map, bool reset, int32_t seed_offset, int32_t middle_slot,
                           bool group_landmasses, int32_t coastal) {
	constexpr uint32_t depth = 0x44;
	civ3::storage_t<Random> rng_storage{};
	const Random rng = civ3::local_view<Random>(rng_storage);
	civ3::storage_t<gaddr<void>> good_at_storage{};
	RecordSlot good_at = civ3::local_view<gaddr<void>>(good_at_storage);
	const auto words = [&](gaddr<int32_t> block, int32_t i) { return civ3::elements(c, block)[u32(i)]; };

	// The luxuries per landmass (each one's first tile in the tiles' order)
	// and the starts per landmass.
	const gaddr<int32_t> luxuries = direct_at<crt::operator_new>(c, depth, u32(continent_count(map)) * 4).as<int32_t>();
	const gaddr<int32_t> starts = direct_at<crt::operator_new>(c, depth, u32(continent_count(map)) * 4).as<int32_t>();
	for (int32_t i = 0; i < continent_count(map); ++i) {
		words(luxuries, i) = 0;
		words(starts, i) = 0;
	}
	int32_t luxury_kinds = 0;
	for (int32_t g = 0; g < record_count(c, depth, map, good_tag); ++g) {
		if (Records::get<biq::Resource>(c, depth, map, good_tag, g, good_at).type() != biq::Resource::luxury) continue;
		for (int32_t t = 0; t < int32_t{map.tile_count()}; ++t) {
			if (resource_of(c, depth, tile_by_index(c, depth, map, t)) != g) continue;
			++words(luxuries, landmass_of(c, depth, tile_by_index(c, depth, map, t)));
			++luxury_kinds;
			break;
		}
	}

	const gaddr<uint32_t> order = direct_at<crt::operator_new>(c, depth, uint32_t{map.tile_count()} * 4).as<uint32_t>();
	const gaddr<int32_t> values = direct_at<crt::operator_new>(c, depth, uint32_t{map.tile_count()} * 4).as<int32_t>();
	rng.state() = u32(plus(plus(map.seed(), seed_offset), 0x16062));
	// The next start's number in the order of placing, from 1.
	int32_t next = 1;
	if (reset) {
		for (int32_t s = 0; s < 32; ++s) {
			start_location(map, s) = -1;
			direct_at<random::step>(c, depth, rng);
		}
	} else {
		start_location(map, 0) = -1;
		for (int32_t s = 1; s <= map.civ_count(); ++s)
			if (start_location(map, s) != -1) ++next;
		for (int k = 0; k < 4; ++k) direct_at<random::step>(c, depth, rng);
	}
	shuffle(c, depth, map, rng, order);
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const Place p = place_of(c, map, civ3::elements(c, order)[u32(i)].get(), "map_place_start_locations");
		words(values, i) = static_cast<int32_t>(
			map.evaluate_site_at(c, depth, u32(p.x) & 0xffff, u32(p.y) & 0xffff));
	}
	direct_at<engine::sort_by_values>(c, depth, map.tile_count(), order, values, true);

	// The first slot without a start, where placed starts go.
	int32_t slot = 1;
	while (slot <= map.civ_count() && start_location(map, slot) != -1) ++slot;
	int32_t placed = 0;
	for (int32_t pass = 0; pass < 8; ++pass) {
		for (int32_t i = 0; next <= map.civ_count() && i < int32_t{map.tile_count()}; ++i) {
			const uint32_t index = civ3::elements(c, order)[u32(i)].get();
			const Place p = place_of(c, map, index, "map_place_start_locations");
			if (pass < 4 && placed < coastal) {
				const int32_t sea = civ3::direct_at<civ3::map::largest_adjacent_sea>(c, depth,
					map, static_cast<int32_t>(u32(p.x) & 0xffff),
					static_cast<int32_t>(u32(p.y) & 0xffff));
				if (sea == -1 || continent(map, sea).tile_count() <= coastal_sea) continue;
			}
			const int32_t row = static_cast<int32_t>(u32(p.y) & 0xffff);
			if (row == 0 || row >= map.height() - 1) continue;
			const auto tile = [&] { return tile_by_index(c, depth, map, static_cast<int32_t>(index)); };
			if (tile().has_feature_19_at(c, depth) || tile().is_water_at(c, depth) ||
			    tile().has_goody_hut_at(c, depth, 0) || direct_at<tile::has_city>(c, depth, tile()) ||
			    direct_at<tile::has_colony>(c, depth, tile()) || has_units(c, depth, tile()) ||
			    tile().has_camp_at(c, depth, 0))
				continue;
			const int32_t landmass = landmass_of(c, depth, tile_at_xy(c, depth, map, p.x, p.y));
			if (pass < 1 && next <= luxury_kinds && words(luxuries, landmass) <= words(starts, landmass)) continue;
			if (continent(map, landmass).tile_count() < start_landmass &&
			    (pass < 2 || continent(map, landmass).tile_count() < small_start_landmass) && pass < 5)
				continue;
			if (pass < 7 && words(values, i) <= 0) continue;
			bool apart = true;
			for (int32_t s = 1; s <= map.civ_count(); ++s) {
				const int32_t other = start_location(map, s);
				if (other == -1) continue;
				const Place o = place_of(c, map, u32(other), "map_place_start_locations");
				if (landmass_of(c, depth, tile_at_xy(c, depth, map, o.x, o.y)) != landmass) continue;
				const int32_t least = pass < 3 ? int32_t{map.civ_distance()} : half_of(map.civ_distance());
				if (start_distance(map, p.x, p.y, o.x, o.y) <= least) {
					apart = false;
					break;
				}
			}
			if (pass < 6 && !apart) continue;
			start_location(map, slot) = static_cast<int32_t>(index);
			tile().set_flags_at(c, depth, static_cast<int32_t>(Tile::features), feature_start, static_cast<int32_t>(~0u), static_cast<int32_t>(~0u));
			++words(starts, landmass);
			++next;
			++placed;
			if (slot <= map.civ_count())
				while (start_location(map, slot) != -1 && ++slot <= map.civ_count()) {}
		}
	}

	if (reset) {
		rng.state() = rng.state() + u32(seed_offset);
		for (int32_t s = 1; s < next; ++s) {
			const int32_t j =
				s == middle_slot ? minus(times(next, 2), 2) / 3 + 1 : draw(c, depth, rng, u32(next - s)) + s;
			if (j == s) continue;
			const int32_t a = start_location(map, s), b = start_location(map, j);
			start_location(map, s) = b;
			start_location(map, j) = a;
		}
	}
	// Each start after the first brought next to the one before it from a
	// later one on the same landmass, where it is on another.
	if (group_landmasses && reset && next > 1) {
		const auto tile_of = [&](int32_t s) { return tile_by_index(c, depth, map, start_location(map, s)); };
		for (int32_t s = 2; s < next; ++s) {
			for (int32_t m = s; m < next; ++m) {
				const Tile t = tile_of(m), before = tile_of(s - 1);
				if (static_cast<int16_t>(landmass_of(c, depth, t)) == static_cast<int16_t>(landmass_of(c, depth, before)))
					continue;
				for (int32_t r = m + 1; r < next; ++r) {
					const Tile u = tile_of(r), b = tile_of(s - 1);
					if (static_cast<int16_t>(landmass_of(c, depth, u)) != static_cast<int16_t>(landmass_of(c, depth, b)))
						continue;
					const int32_t a = start_location(map, m), v = start_location(map, r);
					start_location(map, r) = a;
					start_location(map, m) = v;
					break;
				}
			}
		}
	}
	direct_at<crt::operator_delete>(c, depth, order);
	direct_at<crt::operator_delete>(c, depth, values);
	direct_at<crt::operator_delete>(c, depth, luxuries);
	direct_at<crt::operator_delete>(c, depth, starts);
}

} // namespace civ3::map

CIV3_ADAPTER(map_city_site_blocked, civ3::map::city_site_blocked);
CIV3_ADAPTER(map_camp_site_ok, civ3::map::camp_site_ok);
CIV3_ADAPTER(map_hut_site_ok, civ3::map::hut_site_ok);
CIV3_ADAPTER(map_resource_site_ok, civ3::map::resource_site_ok);
CIV3_ADAPTER(map_place_resources, civ3::map::place_resources);
CIV3_ADAPTER(map_place_huts, civ3::map::place_huts);
CIV3_ADAPTER(map_place_start_locations, civ3::map::place_start_locations);
