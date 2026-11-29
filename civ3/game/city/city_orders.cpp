// City production orders, build queue, and governor settings.

#include "civ3/game/scenario.h"
#include "civ3/game/interface.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"
#include "civ3/game/state.h"
#include <algorithm>

namespace {

using civ3::City;
using civ3::IdList;
using civ3::Map;

int32_t queue_room(int32_t v) { return v < 0 ? 0 : v > City::queue_capacity ? City::queue_capacity : v; }
void copy_entry(const City& city, int32_t to, int32_t from) {
	city.queue()[to].type() = city.queue()[from].type();
	city.queue()[to].id() = city.queue()[from].id();
}

} // namespace

namespace civ3::cities {

gaddr<int32_t> get_order(City city, gaddr<int32_t> type, gaddr<int32_t> id) {
	if (type) deref(type) = city.order().type();
	if (id) deref(id) = city.order().id();
	return id;
}

int32_t order_extra_shields(City city) {
	return city.order().type() == City::improvement ? city.extra_shields().get() : 0;
}

int32_t shields_toward_order(City city) {
	return std::max<int32_t>(static_cast<int32_t>(static_cast<uint32_t>(city.shields()) + static_cast<uint32_t>(order_extra_shields(city))), 0);
}

int32_t order_cost(City city) {
	const int32_t id = city.order().id();
	const Player owner = player(city.owner());
	switch (city.order().type()) {
	case City::nothing: return 0;
	case City::improvement: return players::improvement_cost(owner, id, false);
	case City::unit: return players::unit_cost(owner, id, false);
	// Unchecked saves can supply an unknown order kind (city_read, 0x004bbed0).
	default: return 0;
	}
}

int32_t order_turns(City city, gaddr<CityOrder> order, bool use_stored) {
	const CityOrder o = deref(order);
	return turns_to_build(city, o.type().get(), o.id().get(), use_stored);
}

void set_landmass_rally(City city, int32_t x, int32_t y) {
	const Map map = the_map();
	const auto landmass = [&](const City& k) {
		const uint32_t index = (static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(int32_t{k.y()}) + ((static_cast<uint32_t>(int32_t{k.x()}) & 0xFFFF) >> 1)) & 0xFFFF;
		return map::tile(map, static_cast<int32_t>(index)).landmass_of();
	};
	const int16_t land = landmass(city);
	const IdList cities = the_city_list();
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City other(cities.object(i).as<City>());
		if (!other || other.owner() != city.owner() || landmass(other) != land) continue;
		other.rally_x() = static_cast<int16_t>(x);
		other.rally_y() = static_cast<int16_t>(y);
	}
}

void zoom_to(City city, int32_t opener) {
	civ3::game::the_interface().open_city(city, opener);
}

// Removing at index == queue_count is a no-op.
void queue_set(City city, int32_t type, int32_t id, int32_t index, int32_t op) {
	if (op == queue_remove) {
		if (city.queue_count() == index) return;
		city.queue_count() = queue_room(city.queue_count() - 1);
		for (int32_t i = index; i < city.queue_count(); ++i) copy_entry(city, i, i + 1);
	} else if (op == queue_put) {
		city.queue()[index].type() = type;
		city.queue()[index].id() = id;
		if (index >= city.queue_count()) city.queue_count() = queue_room(city.queue_count() + 1);
	}
}

bool queue_has(City city, int32_t type, int32_t id) {
	for (int32_t k = 0; k < city.queue_count(); ++k)
		if (city.queue()[k].type() == type && city.queue()[k].id() == id) return true;
	return false;
}

bool next_in_queue(City city) {
	if (city.queue_count() == 0) return false;
	bool found = false;
	int32_t type = 0, id = 0;
	do {
		type = city.queue()[0].type();
		id = city.queue()[0].id();
		city.queue_count() = queue_room(city.queue_count() - 1);
		for (int32_t i = 0; i < city.queue_count(); ++i) copy_entry(city, i, i + 1);
		if (type == City::improvement) found = can_build_improvement(city, id, 1u);
		else if (type == City::unit) found = can_build_unit(city, id, true, 1, 0u);
	} while (city.queue_count() != 0 && !found);
	if (found) set_production(city, type, id, 1u);
	return found;
}

// Appends at index == -1; inserting shifts later entries down and drops the last if full.
bool queue_add(City city, int32_t type, int32_t id, int32_t index, bool insert) {
	if (index == -1) index = city.queue_count();
	if (index >= City::queue_capacity) {
		if (!insert) return false;
		index = City::queue_capacity - 1;
	} else if (index < city.queue_count()) {
		if (!insert) return false;
		const int32_t last = city.queue_count() >= City::queue_capacity ? City::queue_capacity - 1 : city.queue_count().get();
		for (int32_t k = last; k > index; --k) copy_entry(city, k, k - 1);
	}
	city.queue_count() = queue_room(static_cast<int32_t>(static_cast<uint32_t>(city.queue_count()) + 1));
	city.queue()[index].type() = type;
	city.queue()[index].id() = id;
	return true;
}

} // namespace civ3::cities

namespace civ3::players {

namespace {

constexpr uint32_t strategies = 20;

bool of_strategy(int32_t type, uint32_t s) {
	return (civ3::the_scenario().unit_types()[type].ai_strategies() & 1u << s) != 0;
}

} // namespace

void add_unit_strategies(Player p, int32_t type, int32_t count) {
	for (uint32_t s = 0; s < strategies; ++s)
		if (of_strategy(type, s)) p.units_in_production()[s] = static_cast<int16_t>(p.units_in_production()[s] + count);
}

void remove_unit_strategies(Player p, int32_t type, int32_t count) {
	for (uint32_t s = 0; s < strategies; ++s) {
		if (!of_strategy(type, s)) continue;
		const int32_t left = static_cast<int32_t>(static_cast<uint32_t>(int32_t{p.units_in_production()[s]}) - static_cast<uint32_t>(count));
		p.units_in_production()[s] = static_cast<int16_t>(std::max<int32_t>(left, 0));
	}
}

} // namespace civ3::players

namespace civ3::game {

uint32_t city_set_governor(City city, uint32_t settings) {
	city.governor() = settings;
	return settings;
}

uint32_t city_get_governor(City city) {
	return city.governor();
}

uint32_t city_set_build_never(City city, uint32_t settings) {
	city.build_never() = settings;
	return settings;
}

uint32_t city_get_build_never(City city) {
	return city.build_never();
}

uint32_t city_set_build_often(City city, uint32_t settings) {
	city.build_often() = settings;
	return settings;
}

uint32_t city_get_build_often(City city) {
	return city.build_often();
}

} // namespace civ3::game
