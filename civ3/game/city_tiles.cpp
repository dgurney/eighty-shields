// A city's citizens at work (civ3/include/civ3/game/city.h): the tiles of
// its area they work, its specialists, the food they eat, and a new citizen
// in its list.
//
// The original inlines the food its citizens eat in each of these, and the
// tiles' index as tile_at's. neighbor_offset's offsets are locals whose
// addresses it passes, or an argument's slot it has read, which stay where
// its frame has them.

#include "civ3/crt/runtime.h"
#include "civ3/game/city.h"
#include "civ3/game/map.h"
#include "civ3/game/random.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/override.h"

#include <utility>

CIV3_RECOMPILED(best_specialist);
CIV3_RECOMPILED(dataio_construct);

namespace {

using civ3::Citizen;
using civ3::City;
using civ3::DataIO;
using civ3::Field;
using civ3::IdList;
using civ3::IdSlot;
using civ3::Map;
using rc::Cpu;

// The tiles of a city's area, and the slots a citizens' list starts with.
constexpr int32_t yield_kinds = 3, first_capacity = 100;
constexpr uint32_t citizen_size = sizeof(Citizen::Layout);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }

int32_t default_citizen(const Cpu& c) { return civ3::the_scenario(c).default_citizen(); }

int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}

// The n-th tile around the city, through neighbor_offset into `dx` and
// `dy`, wrapped by the map's wrap_x and wrap_y.
std::pair<int32_t, int32_t> around(Cpu& c, uint32_t depth, uint32_t dx, uint32_t dy, int32_t n, const City& city) {
	civ3::direct_at<civ3::map::neighbor_offset>(c, depth, n, civ3::gaddr<int32_t>(dx), civ3::gaddr<int32_t>(dy));
	const Map map = civ3::the_map(c);
	const int32_t x = civ3::direct_at<civ3::map::wrap_x>(c, depth, map, plus(city.x(), Field<int32_t>(c.mem, dx)));
	const int32_t y = civ3::direct_at<civ3::map::wrap_y>(c, depth, map, plus(city.y(), Field<int32_t>(c.mem, dy)));
	return {x, y};
}
bool in_bounds(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	return civ3::direct_at<civ3::map::in_bounds>(c, depth, civ3::the_map(c), x, y);
}
civ3::Tile tile_there(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, tile_index(map, x, y));
}

// Its tiles' yields with those of (x, y) added or taken.
void add_yields(Cpu& c, uint32_t depth, const City& city, int32_t x, int32_t y, bool add) {
	for (int32_t k = 0; k < yield_kinds; ++k) {
		const int32_t v = civ3::direct_at<civ3::cities::tile_yield_at>(c, depth, city, k, x, y);
		const int32_t had = city.tile_yields()[u32(k)];
		city.tile_yields()[u32(k)] = add ? plus(had, v) : minus(had, v);
	}
}

// A specialist made a worker of the scenario's default citizen, its tile
// none, and the city's count of specialists one less, at least 0.
void unspecialize(Cpu& c, const City& city, const Citizen& z) {
	z.worker_type() = default_citizen(c);
	z.tile() = 0;
	const int32_t left = minus(city.population().specialists(), 1);
	city.population().specialists() = left < 0 ? 0 : left;
}

// In disorder its people eat what its tiles yield; else the food per
// citizen of those that do not resist, which the original counts inline.
void eat(Cpu& c, const City& city) {
	if (city.status() & City::civil_disorder) {
		city.yields()[City::food_eaten] = city.tile_yields()[0];
	} else {
		const IdList zs = city.citizens();
		int32_t resisting = 0;
		for (int32_t i = 0; i <= zs.last(); ++i) {
			const Citizen z(c, zs.object(i));
			if (z && z.status()) ++resisting;
		}
		const int32_t eating = minus(city.population().size(), resisting);
		city.yields()[City::food_eaten] =
			static_cast<int32_t>(u32(eating) * u32(Field<int32_t>(c.mem, civ3::globals::scenario_food_per_citizen)));
	}
	city.yields()[City::food_surplus] = minus(city.tile_yields()[0], city.yields()[City::food_eaten]);
}

// The food it eats and its yields anew.
void food_and_yields(Cpu& c, const City& city) {
	eat(c, city);
	civ3::direct<civ3::cities::recompute_production>(c, city);
	civ3::direct<civ3::cities::recompute_commerce>(c, city);
	civ3::direct<civ3::cities::recompute_happiness>(c, city);
}

} // namespace

namespace civ3::cities {

// The offsets are locals 0xc and 8 below the entry esp.
void add_or_remove_tile_yield(rc::Cpu& c, City city, int32_t n, bool add) {
	constexpr uint32_t depth = 0xc;
	direct_at<map::neighbor_offset>(c, depth, n, gaddr<int32_t>(c.esp - 0xc), gaddr<int32_t>(c.esp - 8));
	const Map map = the_map(c);
	const auto wrapped = [&](int32_t v, int32_t size, uint32_t wraps) {
		if (!(map.wrap_flags() & wraps)) return v;
		return v < 0 ? plus(v, size) : v >= size ? minus(v, size) : v;
	};
	const int32_t x = wrapped(plus(city.x(), Field<int32_t>(c.mem, c.esp - 0xc)), map.width(), Map::wraps_x);
	const int32_t y = wrapped(plus(city.y(), Field<int32_t>(c.mem, c.esp - 8)), map.height(), Map::wraps_y);
	if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) return;
	add_yields(c, depth, city, x, y, add);
}

void update_food_consumption(rc::Cpu& c, City city) { eat(c, city); }

void recompute_food_and_yields(rc::Cpu& c, City city) { food_and_yields(c, city); }

// The citizen of `first` first, where `count` is above 0, then the others
// from the list's end, while its count of specialists is not below 0.
int32_t reset_specialists(rc::Cpu& c, City city, int32_t count, int32_t first) {
	const IdList zs = city.citizens();
	int32_t reset = 0;
	if (count > 0 && first != -1) {
		const Citizen z(c, zs.object(first));
		if (z && direct<citizens::is_specialist>(c, z)) {
			unspecialize(c, city, z);
			reset = 1;
		}
	}
	for (int32_t i = zs.last(); i >= 0; --i) {
		if (reset >= count || city.population().specialists() < 0) break;
		const Citizen z(c, zs.object(i));
		if (!z || !direct<citizens::is_specialist>(c, z)) continue;
		unspecialize(c, city, z);
		reset = plus(reset, 1);
	}
	if (reset > 0) food_and_yields(c, city);
	return reset;
}

// A worker that does not resist made a specialist of a kind (the best for
// -1) other than the default citizen, its tile let go of. The offsets are
// the kind's argument slot and a local 8 below the entry esp.
bool make_specialist(rc::Cpu& c, City city, Citizen z, int32_t kind) {
	constexpr uint32_t depth = 8;
	if (!z || z.status() || direct<citizens::is_specialist>(c, z)) return false;
	if (kind == -1) kind = static_cast<int32_t>(method_at(c, depth, civ3_best_specialist, city.addr, {0}));
	if (kind == default_citizen(c)) return false;
	z.worker_type() = kind;
	z.mood() = Citizen::specialist;
	const int32_t worked = z.tile();
	if (worked) {
		const auto [x, y] = around(c, depth, c.esp + 8, c.esp - 8, worked, city);
		if (in_bounds(c, depth, x, y)) {
			tile_there(c, depth, x, y).city_area() = -1;
			direct_at<add_or_remove_tile_yield>(c, depth, city, worked, false);
		}
	}
	z.tile() = 0;
	city.population().specialists() = plus(city.population().specialists(), 1);
	food_and_yields(c, city);
	return true;
}

// The first worker that works no tile, resists not and is no specialist
// put to work the n-th tile (none for 0), which joins its area. The offsets
// are locals 0x14 and 0x10, then 0xc and 8, below the entry esp.
bool start_working_tile(rc::Cpu& c, City city, int32_t n) {
	constexpr uint32_t depth = 0x14;
	const IdList zs = city.citizens();
	bool found = false;
	for (int32_t i = 0; i <= zs.last() && !found; ++i) {
		const Citizen z(c, zs.object(i));
		if (!z || z.status() || direct<citizens::is_specialist>(c, z) || z.tile()) continue;
		found = true;
		z.tile() = static_cast<uint8_t>(n);
		if (n == 0) continue;
		const auto [x, y] = around(c, depth, c.esp - 0x14, c.esp - 0x10, n, city);
		if (!in_bounds(c, depth, x, y)) continue;
		tile_there(c, depth, x, y).city_area() = static_cast<int16_t>(city.id().get());
		const auto [x2, y2] = around(c, depth, c.esp - 0xc, c.esp - 8, n, city);
		if (in_bounds(c, depth, x2, y2)) add_yields(c, depth, city, x2, y2, true);
	}
	if (found) food_and_yields(c, city);
	return found;
}

// The n-th tile put to work (`worked`) or let go, nothing for 0: it joins
// the city's area or leaves it, and the city's tiles' yields take its own
// or give them up. The first offsets go to the argument n's slot and the
// local 0xc below the entry esp, the original's wrap_y inlined; the second
// to `worked`'s slot and the local 8 (worked) or 4.
void set_tile_worked(rc::Cpu& c, City city, int32_t n, bool worked) {
	constexpr uint32_t depth = 0x1c;
	if (n == 0) return;
	const Map map = the_map(c);
	const uint32_t dx = c.esp + 4, dy = c.esp - 0xc;
	direct_at<map::neighbor_offset>(c, depth, n, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
	const int32_t x = direct_at<map::wrap_x>(c, depth, map, plus(city.x(), Field<int32_t>(c.mem, dx)));
	int32_t y = plus(city.y(), Field<int32_t>(c.mem, dy));
	const int32_t height = map.height();
	if (map.wrap_flags() & Map::wraps_y) {
		if (y < 0) y = plus(height, y);
		else if (y >= height) y = minus(y, height);
	}
	if (x < 0 || x >= map.width() || y < 0 || y >= height) return;
	direct_at<map::tile>(c, depth, map, tile_index(map, x, y)).city_area() =
	    worked ? static_cast<int16_t>(city.id().get()) : int16_t{-1};
	const auto [x2, y2] = around(c, depth, c.esp + 8, c.esp - (worked ? 8 : 4), n, city);
	if (x2 >= 0 && x2 < map.width() && y2 >= 0 && y2 < map.height()) add_yields(c, depth, city, x2, y2, worked);
}

// The worker of the n-th tile let go of it, which leaves its area; true
// for none. The offsets are locals 8 and 4 below the entry esp.
bool stop_working_tile(rc::Cpu& c, City city, int32_t n) {
	constexpr uint32_t depth = 8;
	if (n == 0) return true;
	const IdList zs = city.citizens();
	bool found = false;
	for (int32_t i = 0; i <= zs.last() && !found; ++i) {
		const Citizen z(c, zs.object(i));
		if (!z || z.tile() != n) continue;
		z.tile() = 0;
		found = true;
		const auto [x, y] = around(c, depth, c.esp - 8, c.esp - 4, n, city);
		if (!in_bounds(c, depth, x, y)) continue;
		tile_there(c, depth, x, y).city_area() = -1;
		direct_at<add_or_remove_tile_yield>(c, depth, city, n, false);
	}
	if (found) food_and_yields(c, city);
	return found;
}

} // namespace civ3::cities

namespace civ3::citizens {

// Its two-way draw, of the game's random numbers, is kept in unknown_12c.
void init(rc::Cpu& c, Citizen z, int32_t index, int32_t city_id, int32_t race) {
	z.race_turn() = the_game(c).turn();
	z.index() = index;
	z.city_id() = city_id;
	z.race() = race;
	z.unknown_12c() = static_cast<int32_t>(direct<random::draw>(c, the_game(c).random(), 2) & 0xFFFF);
	z.worker_type() = default_citizen(c);
	z.status() = 0;
	z.tile() = 0;
	z.mood() = Citizen::content;
	z.owner_race() = -1;
	z.owner_turn() = -1;
}

// The list made with 100 free slots where it has none, its slots doubled
// where all are taken, and a new citizen, constructed as the CITY record's
// read constructs one, put in its first free slot or after its last; none
// where the allocation fails, which leaves the slot empty.
Citizen add_to(rc::Cpu& c, IdList list, gaddr<int32_t> id) {
	if (!list.slots().get()) {
		list.capacity() = first_capacity;
		list.slots().set(direct<crt::operator_new>(c, u32(first_capacity) * sizeof(IdSlot::Layout)).addr);
		list.free_head() = -1;
		list.free_count() = 0;
		list.last() = -1;
		for (int32_t k = 0; k < list.capacity(); ++k) {
			list.slots()[u32(k)].next_free() = -1;
			list.slots()[u32(k)].item() = 0;
		}
	}
	const int32_t had = list.capacity();
	if (list.last() == had - 1 && list.free_count() == 0) {
		const uint32_t old = list.slots().get();
		list.capacity() = had * 2;
		list.slots().set(direct<crt::operator_new>(c, u32(list.capacity()) * sizeof(IdSlot::Layout)).addr);
		for (int32_t k = 0; k < list.capacity(); ++k) {
			const IdSlot slot = list.slots()[u32(k)];
			if (k < had) {
				const IdSlot from(c, old + u32(k) * sizeof(IdSlot::Layout));
				slot.next_free() = from.next_free();
				slot.item() = from.item();
			} else {
				slot.next_free() = -1;
				slot.item() = 0;
			}
		}
		direct<crt::operator_delete>(c, gaddr<void>(old));
	}
	int32_t at;
	if (list.free_count() > 0) {
		at = list.free_head();
		list.free_count() -= 1;
		list.free_head() = list.slots()[u32(at)].next_free();
	} else {
		list.last() += 1;
		at = list.last();
	}
	const Citizen z(c, direct<crt::operator_new>(c, citizen_size).addr);
	uint32_t item = 0;
	if (z) {
		call_method(c, civ3_dataio_construct, z.addr);
		z.item_vtable() = globals::list_item_vtable;
		z.io().vtable() = globals::citizen_vtable;
		z.item_vtable() = globals::citizen_item_vtable;
		z.status() = 0;
		z.tile() = 0;
		z.tip().bytes()[0] = 0;
		z.mood() = Citizen::content;
		z.unknown_12c() = 0;
		z.race_turn() = 0;
		z.city_id() = -1;
		z.index() = -1;
		z.worker_type() = 0;
		z.race() = 0;
		z.owner_race() = -1;
		z.owner_turn() = -1;
		z.io().fourcc() = call_import(c, imports::mmioStringToFOURCCA, {globals::str_ctzn, DataIO::mmio_toupper});
		z.io().set_block(c, z.status().addr, z.owner_turn().addr, 4);
		item = z.addr + IdList::item_base;
	}
	list.slots()[u32(at)].item() = item;
	list.slots()[u32(at)].next_free() = -1;
	if (id.addr) Field<int32_t>(c.mem, id.addr) = at;
	const uint32_t placed = list.slots()[u32(at)].item();
	return {c, placed ? placed - IdList::item_base : 0};
}

} // namespace civ3::citizens

CIV3_ADAPTER(city_add_or_remove_tile_yield, civ3::cities::add_or_remove_tile_yield);
CIV3_ADAPTER(city_update_food_consumption, civ3::cities::update_food_consumption);
CIV3_ADAPTER(city_recompute_food_and_yields, civ3::cities::recompute_food_and_yields);
CIV3_ADAPTER(city_reset_specialists, civ3::cities::reset_specialists);
CIV3_ADAPTER(city_make_specialist, civ3::cities::make_specialist);
CIV3_ADAPTER(city_start_working_tile, civ3::cities::start_working_tile);
CIV3_ADAPTER(city_stop_working_tile, civ3::cities::stop_working_tile);
CIV3_ADAPTER(city_set_tile_worked, civ3::cities::set_tile_worked);
CIV3_ADAPTER(citizen_init, civ3::citizens::init);
CIV3_ADAPTER(citizen_list_add, civ3::citizens::add_to);
