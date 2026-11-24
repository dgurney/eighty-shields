// A city's order (civ3/include/civ3/game/city.h): what it builds, its cost,
// the shields toward it and the turns it takes, and the city screen opened
// on the city.

#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/guest/override.h"
#include "civ3/ui/city_form.h"

CIV3_HAND_WRITTEN(player_improvement_cost);
CIV3_HAND_WRITTEN(player_unit_cost);

namespace {

using civ3::City;
using civ3::IdList;
using civ3::Map;
using civ3::Tile;
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t at_least_0(int32_t v) { return v < 0 ? 0 : v; }
int32_t queue_room(int32_t v) { return v < 0 ? 0 : v > City::queue_capacity ? City::queue_capacity : v; }
void copy_entry(const City& city, int32_t to, int32_t from) {
	city.queue()[u32(to)].type() = city.queue()[u32(from)].type();
	city.queue()[u32(to)].id() = city.queue()[u32(from)].id();
}

} // namespace

namespace civ3::cities {

void get_order(rc::Cpu& c, City city, gaddr<int32_t> type, gaddr<int32_t> id) {
	if (type.addr) Field<int32_t>(c.mem, type.addr) = city.order().type();
	if (id.addr) Field<int32_t>(c.mem, id.addr) = city.order().id();
	// The original leaves the second pointer in eax.
	c.eax = id.addr;
}

int32_t order_extra_shields(rc::Cpu&, City city) {
	return city.order().type() == City::improvement ? city.extra_shields().get() : 0;
}

int32_t shields_toward_order(rc::Cpu& c, City city) {
	return at_least_0(static_cast<int32_t>(u32(city.shields()) + u32(order_extra_shields(c, city))));
}

// An order of no known type, which nothing sets, costs what the original's
// slot holds there: the city's address, which its `push ecx` saved.
int32_t order_cost(rc::Cpu& c, City city) {
	const int32_t id = city.order().id();
	const uint32_t owner = player(c, city.owner()).addr;
	switch (city.order().type()) {
	case City::nothing: return 0;
	case City::improvement: return static_cast<int32_t>(call_method(c, civ3_player_improvement_cost, owner, {u32(id), 0}));
	case City::unit: return static_cast<int32_t>(call_method(c, civ3_player_unit_cost, owner, {u32(id), 0}));
	default: return static_cast<int32_t>(city.addr);
	}
}

int32_t order_turns(rc::Cpu& c, City city, gaddr<CityOrder> order, bool use_stored) {
	const CityOrder o(c, order.addr);
	return direct<turns_to_build>(c, city, o.type().get(), o.id().get(), use_stored);
}

// The rally point (x, y, words) of each city of its owner's on its landmass,
// as the original walks the city list and asks each city's tile.
void set_landmass_rally(rc::Cpu& c, City city, int32_t x, int32_t y) {
	const Map map = the_map(c);
	const auto landmass = [&](const City& k) {
		const uint32_t index = (u32(map.width() >> 1) * u32(int32_t{k.y()}) + ((u32(int32_t{k.x()}) & 0xFFFF) >> 1)) & 0xFFFF;
		return static_cast<int16_t>(call_virtual(c, direct<map::tile>(c, map, static_cast<int32_t>(index)).addr, Tile::get_landmass_slot));
	};
	const int16_t land = landmass(city);
	const IdList cities = the_city_list(c);
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City other(c, cities.object(i));
		if (!other || other.owner() != city.owner() || landmass(other) != land) continue;
		other.rally_x() = static_cast<int16_t>(x);
		other.rally_y() = static_cast<int16_t>(y);
	}
}

void zoom_to(rc::Cpu& c, City city, int32_t opener) {
	direct<ui::city_form_show>(c, CityForm(c, globals::city_form), city.addr, opener);
}

// Removing an entry other than the one at the count shortens the queue and
// moves the later ones up; removing the one at the count does nothing.
void queue_set(rc::Cpu&, City city, int32_t type, int32_t id, int32_t index, int32_t op) {
	if (op == queue_remove) {
		if (city.queue_count() == index) return;
		city.queue_count() = queue_room(city.queue_count() - 1);
		for (int32_t i = index; i < city.queue_count(); ++i) copy_entry(city, i, i + 1);
	} else if (op == queue_put) {
		city.queue()[u32(index)].type() = type;
		city.queue()[u32(index)].id() = id;
		if (index >= city.queue_count()) city.queue_count() = queue_room(city.queue_count() + 1);
	}
}

bool queue_has(rc::Cpu&, City city, int32_t type, int32_t id) {
	for (int32_t k = 0; k < city.queue_count(); ++k)
		if (city.queue()[u32(k)].type() == type && city.queue()[u32(k)].id() == id) return true;
	return false;
}

bool next_in_queue(rc::Cpu& c, City city) {
	if (city.queue_count() == 0) return false;
	bool found = false;
	int32_t type = 0, id = 0;
	do {
		type = city.queue()[0].type();
		id = city.queue()[0].id();
		city.queue_count() = queue_room(city.queue_count() - 1);
		for (int32_t i = 0; i < city.queue_count(); ++i) copy_entry(city, i, i + 1);
		if (type == City::improvement) found = direct<can_build_improvement>(c, city, id, 1u);
		else if (type == City::unit) found = direct<can_build_unit>(c, city, id, true, 1, 0u);
	} while (city.queue_count() != 0 && !found);
	if (found) direct<set_production>(c, city, type, id, 1u);
	return found;
}

// An entry at the queue's end where `index` is -1; one before the end, or
// past the queue's room (put last), only with `insert`, which moves the
// entries from it on down, the last falling off a full queue.
bool queue_add(rc::Cpu&, City city, int32_t type, int32_t id, int32_t index, bool insert) {
	if (index == -1) index = city.queue_count();
	if (index >= City::queue_capacity) {
		if (!insert) return false;
		index = City::queue_capacity - 1;
	} else if (index < city.queue_count()) {
		if (!insert) return false;
		const int32_t last = city.queue_count() >= City::queue_capacity ? City::queue_capacity - 1 : city.queue_count().get();
		for (int32_t k = last; k > index; --k) copy_entry(city, k, k - 1);
	}
	city.queue_count() = queue_room(static_cast<int32_t>(u32(city.queue_count()) + 1));
	city.queue()[u32(index)].type() = type;
	city.queue()[u32(index)].id() = id;
	return true;
}

} // namespace civ3::cities

namespace civ3::players {

namespace {

constexpr uint32_t strategies = 20;

bool of_strategy(const rc::Cpu& c, int32_t type, uint32_t s) {
	return (Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(type)].ai_strategies() & 1u << s) != 0;
}

} // namespace

void add_unit_strategies(rc::Cpu& c, Player p, int32_t type, int32_t count) {
	for (uint32_t s = 0; s < strategies; ++s)
		if (of_strategy(c, type, s)) p.units_in_production()[s] = static_cast<int16_t>(p.units_in_production()[s] + count);
}

void remove_unit_strategies(rc::Cpu& c, Player p, int32_t type, int32_t count) {
	for (uint32_t s = 0; s < strategies; ++s) {
		if (!of_strategy(c, type, s)) continue;
		const int32_t left = static_cast<int32_t>(u32(int32_t{p.units_in_production()[s]}) - u32(count));
		p.units_in_production()[s] = static_cast<int16_t>(at_least_0(left));
	}
}

} // namespace civ3::players

CIV3_ADAPTER(player_add_unit_strategies, civ3::players::add_unit_strategies);
CIV3_ADAPTER(player_remove_unit_strategies, civ3::players::remove_unit_strategies);
CIV3_ADAPTER(city_get_order, civ3::cities::get_order);
CIV3_ADAPTER(city_order_extra_shields, civ3::cities::order_extra_shields);
CIV3_ADAPTER(city_shields_toward_order, civ3::cities::shields_toward_order);
CIV3_ADAPTER(city_order_cost, civ3::cities::order_cost);
CIV3_ADAPTER(city_order_turns, civ3::cities::order_turns);
CIV3_ADAPTER(city_zoom_to, civ3::cities::zoom_to);
CIV3_ADAPTER(city_set_landmass_rally, civ3::cities::set_landmass_rally);
CIV3_ADAPTER(city_queue_set, civ3::cities::queue_set);
CIV3_ADAPTER(city_next_in_queue, civ3::cities::next_in_queue);
CIV3_ADAPTER(city_queue_add, civ3::cities::queue_add);
CIV3_ADAPTER(city_queue_has, civ3::cities::queue_has);
