// A city's citizens at work (civ3/include/civ3/game/city.h): the tiles of
// its area they work, its specialists, the food they eat, and a new citizen
// in its list.
//
// The original inlines the food its citizens eat in each of these, and the
// tiles' index as tile_at's. neighbor_offset's offsets are locals whose
// addresses it passes, or an argument's slot it has read, which stay where
// its frame has them.

#include "civ3/guest/bytes.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/guest/frame.h"
#include "civ3/game/source_literals.h"
#include "civ3/guest/view.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/citizen.h"
#include "civ3/game/city.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/guest/override.h"

#include <utility>

namespace {

using civ3::Citizen;
using civ3::City;
using civ3::DataIO;
using civ3::IdList;
using civ3::IdSlot;
using civ3::Map;
// The yields a tile gives (food, shields and commerce), and the slots a
// citizens' list starts with.
constexpr int32_t yield_kinds = 3, first_capacity = 100;
constexpr uint32_t citizen_size = sizeof(Citizen::Layout);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }

int32_t default_citizen() { return civ3::the_scenario().default_citizen(); }

int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}

// The n-th tile around the city, through neighbor_offset into `dx` and
// `dy`, wrapped by the map's wrap_x and wrap_y.
std::pair<int32_t, int32_t> around(civ3::Local<int32_t> dx, civ3::Local<int32_t> dy, int32_t n, const City& city) {
	civ3::map::neighbor_offset(n, dx.ptr(), dy.ptr());
	const Map map = civ3::the_map();
	const int32_t x = civ3::map::wrap_x(map, plus(city.x(), dx));
	const int32_t y = civ3::map::wrap_y(map, plus(city.y(), dy));
	return {x, y};
}
bool in_bounds(int32_t x, int32_t y) {
	return civ3::map::in_bounds(civ3::the_map(), x, y);
}
civ3::Tile tile_there(int32_t x, int32_t y) {
	const Map map = civ3::the_map();
	return civ3::map::tile(map, tile_index(map, x, y));
}

// Its tiles' yields with those of (x, y) added or taken.
void add_yields(const City& city, int32_t x, int32_t y, bool add) {
	for (int32_t k = 0; k < yield_kinds; ++k) {
		const int32_t v = civ3::cities::tile_yield_at(city, k, x, y);
		const int32_t had = city.tile_yields()[u32(k)];
		city.tile_yields()[u32(k)] = add ? plus(had, v) : minus(had, v);
	}
}

// A specialist made a worker of the scenario's default citizen, its tile
// none, and the city's count of specialists one less, at least 0.
void unspecialize(const City& city, const Citizen& z) {
	z.worker_type() = default_citizen();
	z.tile() = 0;
	const int32_t left = minus(city.population().specialists(), 1);
	city.population().specialists() = left < 0 ? 0 : left;
}

// In disorder its people eat what its tiles yield; else the food per
// citizen of those that do not resist, which the original counts inline.
void eat(const City& city) {
	if (city.status() & City::civil_disorder) {
		city.yields()[City::food_eaten] = city.tile_yields()[0];
	} else {
		const IdList zs = city.citizens();
		int32_t resisting = 0;
		for (int32_t i = 0; i <= zs.last(); ++i) {
			const Citizen z(zs.object(i).as<Citizen>());
			if (z && z.status()) ++resisting;
		}
		const int32_t eating = minus(city.population().size(), resisting);
		city.yields()[City::food_eaten] =
			static_cast<int32_t>(u32(eating) * u32(civ3::the_scenario().rules().food_per_citizen()));
	}
	city.yields()[City::food_surplus] = minus(city.tile_yields()[0], city.yields()[City::food_eaten]);
}

// The food it eats and its yields anew.
void food_and_yields(const City& city) {
	eat(city);
	civ3::cities::recompute_production(city);
	civ3::cities::recompute_commerce(city);
	civ3::cities::recompute_happiness(city);
}

} // namespace

namespace civ3::cities {

// The offsets are locals 0xc and 8 below the entry esp.
void add_or_remove_tile_yield(City city, int32_t n, bool add) {
	civ3::storage_t<int32_t> x_storage{};
	civ3::storage_t<int32_t> y_storage{};
	map::neighbor_offset(n, civ3::local_view<int32_t>(x_storage).ptr(), civ3::local_view<int32_t>(y_storage).ptr());
	const Map map = the_map();
	const auto wrapped = [&](int32_t v, int32_t size, uint32_t wraps) {
		if (!(map.wrap_flags() & wraps)) return v;
		return v < 0 ? plus(v, size) : v >= size ? minus(v, size) : v;
	};
	const int32_t x = wrapped(plus(city.x(), civ3::local_view<int32_t>(x_storage)), map.width(), Map::wraps_x);
	const int32_t y = wrapped(plus(city.y(), civ3::local_view<int32_t>(y_storage)), map.height(), Map::wraps_y);
	if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) return;
	add_yields(city, x, y, add);
}

void update_food_consumption(City city) { eat(city); }

void recompute_food_and_yields(City city) { food_and_yields(city); }

// The citizen of `first` first, where `count` is above 0, then the others
// from the list's end, while its count of specialists is not below 0.
int32_t reset_specialists(City city, int32_t count, int32_t first) {
	const IdList zs = city.citizens();
	int32_t reset = 0;
	if (count > 0 && first != -1) {
		const Citizen z(zs.object(first).as<Citizen>());
		if (z && citizens::is_specialist(z)) {
			unspecialize(city, z);
			reset = 1;
		}
	}
	for (int32_t i = zs.last(); i >= 0; --i) {
		if (reset >= count || city.population().specialists() < 0) break;
		const Citizen z(zs.object(i).as<Citizen>());
		if (!z || !citizens::is_specialist(z)) continue;
		unspecialize(city, z);
		reset = plus(reset, 1);
	}
	if (reset > 0) food_and_yields(city);
	return reset;
}

// The kind of specialist whose yield `k` (0 luxury, 1 research, 2 tax:
// every caller's is 0) is the highest of those the owner has the tech of,
// the default citizen's to begin with, which wins ties and needs no tech.
int32_t best_specialist(City city, int32_t k) {
	const auto kinds = [&] { return civ3::the_scenario().citizens(); };
	const auto yield = [&](int32_t kind) {
		static constexpr auto yields = {&biq::Citizen::luxury, &biq::Citizen::research, &biq::Citizen::tax};
		const biq::Citizen citizen = kinds()[u32(kind)];
		return (citizen.*yields.begin()[k])().get();
	};
	const int32_t first = default_citizen();
	int32_t best = first, most = yield(first);
	for (int32_t kind = 0; kind < the_scenario().citizen_count(); ++kind) {
		if (kind == default_citizen()) continue;
		if (!players::has_tech(player(city.owner()), kinds()[u32(kind)].required_tech())) continue;
		if (yield(kind) > most) {
			most = yield(kind);
			best = kind;
		}
	}
	return best;
}

// Whether a worker can be made a specialist: one that does not resist and
// is no specialist; with `any`, that is enough; else one that also works no
// tile, or the food of the tile the city gives up first (its slot
// worst_worked_tile) no more than its surplus, at least 0. The offsets are
// locals 4 and 8 below the entry esp.
bool can_add_specialist(City city, bool any) {
	const IdList zs = city.citizens();
	const auto worker = [&](int32_t i) {
		const Citizen z(zs.object(i).as<Citizen>());
		return z && !z.status() && !citizens::is_specialist(z) ? z : Citizen(0);
	};
	bool found = false;
	for (int32_t i = 0; i <= zs.last() && !found; ++i) found = static_cast<bool>(worker(i));
	if (!found) return false;
	if (any) return true;
	if (zs.last() >= 0) {
		int32_t idle = 0;
		for (int32_t i = 0; i <= zs.last(); ++i) {
			const Citizen z = worker(i);
			if (z && !z.tile()) ++idle;
		}
		if (idle) return true;
	}
	const int32_t worst = static_cast<int32_t>(city.worst_worked_tile());
	if (!worst) return false;
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	map::neighbor_offset(worst, dx.ptr(), dy.ptr());
	const Map map = the_map();
	const uint8_t wraps = map.wrap_flags();
	int32_t y = plus(city.y(), dy);
	if (wraps & Map::wraps_y) y = y < 0 ? plus(map.height(), y) : y >= map.height() ? minus(y, map.height()) : y;
	int32_t x = plus(city.x(), dx);
	if (wraps & Map::wraps_x) x = x < 0 ? plus(x, map.width()) : x >= map.width() ? minus(x, map.width()) : x;
	const int32_t surplus = city.yields()[City::food_surplus];
	return tile_yield_at(city, 0, x, y) <= (surplus > 0 ? surplus : 0);
}

// Up to `count` workers that do not resist made specialists of `kind` (the
// best for -1, the first time; none for the default citizen): first those
// that work no tile; else, without `any`, those that work the tile the city
// gives up first (its slot worst_worked_tile, asked anew for each), whose
// tile is let go of. The food and yields anew if any was. The offsets are
// locals 0xc and 8 below the entry esp. Returns those made.
int32_t add_specialists(City city, int32_t count, bool any, int32_t kind) {
	civ3::storage_t<int32_t> result_storage{};
	civ3::storage_t<int32_t> result_value{};
	const IdList zs = city.citizens();
	const auto worker = [&](int32_t i) {
		const Citizen z(zs.object(i).as<Citizen>());
		return z && !z.status() && !citizens::is_specialist(z) ? z : Citizen(0);
	};
	int32_t made = 0;
	if (count <= 0) return 0;
	for (;;) {
		Citizen z(0);
		for (int32_t i = 0; i <= zs.last() && !z; ++i)
			if (const Citizen w = worker(i); w && !w.tile()) z = w;
		if (!z) {
			if (any) break;
			const uint32_t worst = static_cast<uint32_t>(city.worst_worked_tile());
			for (int32_t i = 0; i <= zs.last() && !z; ++i)
				if (const Citizen w = worker(i); w && w.tile() == worst) z = w;
			if (!z) break;
		}
		if (kind == -1) kind = best_specialist(city, 0);
		if (kind == default_citizen()) break;
		z.worker_type() = kind;
		if (kind != default_citizen()) z.mood() = Citizen::specialist;
		const int32_t worked = z.tile();
		if (worked) {
			const auto [x, y] = around(civ3::local_view<int32_t>(result_storage), civ3::local_view<int32_t>(result_value), worked, city);
			if (in_bounds(x, y)) {
				tile_there(x, y).city_area() = -1;
				add_or_remove_tile_yield(city, worked, false);
			}
		}
		z.tile() = 0;
		city.population().specialists() = plus(city.population().specialists(), 1);
		if (++made >= count) break;
	}
	if (made > 0) food_and_yields(city);
	return made;
}

// While a worker can be made a specialist and the city's unhappy citizens
// outnumber its happy ones, one is made an entertainer, the best specialist
// of luxury, until none can be.
void restore_order(City city) {
	const IdList zs = city.citizens();
	const auto in_mood = [&](int32_t mood) {
		int32_t n = 0;
		for (int32_t i = 0; i <= zs.last(); ++i)
			if (const Citizen z(zs.object(i).as<Citizen>()); z && z.mood() == mood) ++n;
		return n;
	};
	while (can_add_specialist(city, false)) {
		const int32_t happy = in_mood(Citizen::happy);
		if (in_mood(Citizen::unhappy) <= happy) return;
		if (!add_specialists(city, 1, false, best_specialist(city, 0))) return;
	}
}

// A worker that does not resist made a specialist of a kind (the best for
// -1) other than the default citizen, its tile let go of. The offsets are
// the kind's argument slot and a local 8 below the entry esp.
bool make_specialist(City city, Citizen z, int32_t kind) {
	civ3::storage_t<int32_t> result_storage{};
	int32_t kind_slot_storage = kind;
	if (!z || z.status() || citizens::is_specialist(z)) return false;
	if (kind == -1) kind = static_cast<int32_t>(best_specialist(city, 0));
	if (kind == default_citizen()) return false;
	z.worker_type() = kind;
	z.mood() = Citizen::specialist;
	const int32_t worked = z.tile();
	if (worked) {
		const auto [x, y] = around(civ3::local_view<int32_t>(kind_slot_storage), civ3::local_view<int32_t>(result_storage), worked, city);
		if (in_bounds(x, y)) {
			tile_there(x, y).city_area() = -1;
			add_or_remove_tile_yield(city, worked, false);
		}
	}
	z.tile() = 0;
	city.population().specialists() = plus(city.population().specialists(), 1);
	food_and_yields(city);
	return true;
}

// The first worker that works no tile, resists not and is no specialist
// put to work the n-th tile (none for 0), which joins its area. The offsets
// are locals 0x14 and 0x10, then 0xc and 8, below the entry esp.
bool start_working_tile(City city, int32_t n) {
	civ3::storage_t<int32_t> result_storage{};
	civ3::storage_t<int32_t> result_value{};
	civ3::storage_t<int32_t> result_value_2{};
	civ3::storage_t<int32_t> result_value_3{};
	const IdList zs = city.citizens();
	bool found = false;
	for (int32_t i = 0; i <= zs.last() && !found; ++i) {
		const Citizen z(zs.object(i).as<Citizen>());
		if (!z || z.status() || citizens::is_specialist(z) || z.tile()) continue;
		found = true;
		z.tile() = static_cast<uint8_t>(n);
		if (n == 0) continue;
		const auto [x, y] = around(civ3::local_view<int32_t>(result_storage), civ3::local_view<int32_t>(result_value), n, city);
		if (!in_bounds(x, y)) continue;
		tile_there(x, y).city_area() = static_cast<int16_t>(city.id().get());
		const auto [x2, y2] = around(civ3::local_view<int32_t>(result_value_2), civ3::local_view<int32_t>(result_value_3), n, city);
		if (in_bounds(x2, y2)) add_yields(city, x2, y2, true);
	}
	if (found) food_and_yields(city);
	return found;
}

// The n-th tile put to work (`worked`) or let go, nothing for 0: it joins
// the city's area or leaves it, and the city's tiles' yields take its own
// or give them up. The first offsets go to the argument n's slot and the
// local 0xc below the entry esp, the original's wrap_y inlined; the second
// to `worked`'s slot and the local 8 (worked) or 4.
void set_tile_worked(City city, int32_t n, bool worked) {
	civ3::storage_t<int32_t> result_storage = static_cast<int32_t>(worked);
	civ3::storage_t<int32_t> result_value{};
	int32_t n_slot_storage = n;
	if (n == 0) return;
	const Map map = the_map();
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(n_slot_storage), dy = civ3::local_view<int32_t>(dy_storage);
	map::neighbor_offset(n, dx.ptr(), dy.ptr());
	const int32_t x = map::wrap_x(map, plus(city.x(), dx));
	int32_t y = plus(city.y(), dy);
	const int32_t height = map.height();
	if (map.wrap_flags() & Map::wraps_y) {
		if (y < 0) y = plus(height, y);
		else if (y >= height) y = minus(y, height);
	}
	if (x < 0 || x >= map.width() || y < 0 || y >= height) return;
	map::tile(map, tile_index(map, x, y)).city_area() =
	    worked ? static_cast<int16_t>(city.id().get()) : int16_t{-1};
	const auto [x2, y2] = around(civ3::local_view<int32_t>(result_storage), civ3::local_view<int32_t>(result_value), n, city);
	if (x2 >= 0 && x2 < map.width() && y2 >= 0 && y2 < map.height()) add_yields(city, x2, y2, worked);
}

// The worker of the n-th tile let go of it, which leaves its area; true
// for none. The offsets are locals 8 and 4 below the entry esp.
bool stop_working_tile(City city, int32_t n) {
	civ3::storage_t<int32_t> result_storage{};
	civ3::storage_t<int32_t> result_value{};
	if (n == 0) return true;
	const IdList zs = city.citizens();
	bool found = false;
	for (int32_t i = 0; i <= zs.last() && !found; ++i) {
		const Citizen z(zs.object(i).as<Citizen>());
		if (!z || z.tile() != n) continue;
		z.tile() = 0;
		found = true;
		const auto [x, y] = around(civ3::local_view<int32_t>(result_storage), civ3::local_view<int32_t>(result_value), n, city);
		if (!in_bounds(x, y)) continue;
		tile_there(x, y).city_area() = -1;
		add_or_remove_tile_yield(city, n, false);
	}
	if (found) food_and_yields(city);
	return found;
}

} // namespace civ3::cities

namespace civ3::citizens {

// Its two-way draw, of the game's random numbers, is kept in unknown_12c.
void init(Citizen z, int32_t index, int32_t city_id, int32_t race) {
	z.race_turn() = the_game().turn();
	z.index() = index;
	z.city_id() = city_id;
	z.race() = race;
	z.unknown_12c() = static_cast<int32_t>(random::draw(the_game().random(), 2) & 0xFFFF);
	z.worker_type() = default_citizen();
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
Citizen add_to(IdList list, gaddr<int32_t> id) {
	if (!list.slots().get()) {
		list.capacity() = first_capacity;
		list.slots().set(crt::operator_new(u32(first_capacity) * sizeof(IdSlot::Layout)).as<civ3::IdSlot>());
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
		const Bytes old(list.slots());
		list.capacity() = had * 2;
		list.slots().set(crt::operator_new(u32(list.capacity()) * sizeof(IdSlot::Layout)).as<civ3::IdSlot>());
		for (int32_t k = 0; k < list.capacity(); ++k) {
			const IdSlot slot = list.slots()[u32(k)];
			if (k < had) {
				const IdSlot from = old.at<IdSlot>(u32(k) * sizeof(IdSlot::Layout));
				slot.next_free() = from.next_free();
				slot.item() = from.item();
			} else {
				slot.next_free() = -1;
				slot.item() = 0;
			}
		}
		crt::operator_delete(old.ptr());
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
	const Citizen z = Citizen(crt::operator_new(citizen_size).as<Citizen>());
	civ3::gaddr<civ3::IdItem> item = nullptr;
	if (z) {
		civ3::engine::dataio_construct(z.io());
		z.list_item().vtable() = CIV3_VTABLE(list_item_vtable);
		z.io().vtable() = CIV3_VTABLE(citizen_vtable);
		z.list_item().vtable() = CIV3_VTABLE(citizen_item_vtable);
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
		z.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::civ3::source_literals::str_ctzn.get()), true);
		z.io().set_block(z, civ3::citizen_block);
		item = z.list_item().ptr();
	}
	list.slots()[u32(at)].item() = item;
	list.slots()[u32(at)].next_free() = -1;
	if (id) deref(id).set(at);
	return {list.slots()[u32(at)].object_address().as<Citizen>()};
}

} // namespace civ3::citizens

