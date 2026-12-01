// City production orders, build queue, and governor settings.

#include "civ3/game/scenario.h"
#include "civ3/game/interface.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/globals.h"
#include "civ3/exe_names.h"
#include "civ3/game/state.h"
#include <algorithm>

namespace {

using civ3::City;
using civ3::IdList;
using civ3::Map;

int32_t queue_room(int32_t v) { return v < 0 ? 0 : v > City::queue_capacity ? City::queue_capacity : v; }
void copy_entry(City* city, int32_t to, int32_t from) {
	city->queue[to].type = city->queue[from].type;
	city->queue[to].id = city->queue[from].id;
}

} // namespace

int32_t* civ3::City::get_order(int32_t* type, int32_t* id) {
	City* city = this;
	if (type) (*type) = city->order.type;
	if (id) (*id) = city->order.id;
	return id;
}

int32_t civ3::City::order_extra_shields() {
	City* city = this;
	return city->order.type == City::improvement ? city->extra_shields : 0;
}

int32_t civ3::City::shields_toward_order() {
	City* city = this;
	return std::max<int32_t>(static_cast<int32_t>(static_cast<uint32_t>(city->shields) + static_cast<uint32_t>(city->order_extra_shields())), 0);
}

int32_t civ3::City::order_cost(civ3::GameState& rules_state) {
	City* city = this;
	const int32_t id = city->order.id;
	Player* owner = player(rules_state, city->owner);
	switch (city->order.type) {
	case City::nothing: return 0;
	case City::improvement: return owner->improvement_cost(rules_state, id, false);
	case City::unit: return owner->unit_cost(rules_state, id, false);
	// Unchecked saves can supply an unknown order kind (CityBase::read, 0x004bbed0).
	default: return 0;
	}
}

int32_t civ3::City::order_turns(civ3::GameState& rules_state, CityOrder* order, bool use_stored) {
	City* city = this;
	CityOrder* o = order;
	return city->turns_to_build(rules_state, o->type, o->id, use_stored);
}

void civ3::City::set_landmass_rally(civ3::GameState& rules_state, int32_t x, int32_t y) {
	City* city = this;
	Map* map = &rules_state.scenario.map;
	const auto landmass = [&](City* k) {
		const uint32_t index = (static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(int32_t{k->y}) + ((static_cast<uint32_t>(int32_t{k->x}) & 0xFFFF) >> 1)) & 0xFFFF;
		return map->tile(rules_state, static_cast<int32_t>(index))->landmass_of();
	};
	const int16_t land = landmass(city);
	IdList* cities = &rules_state.city_list;
	for (int32_t i = 0; i <= cities->last; ++i) {
		City* other(static_cast<City*>(cities->object(i)));
		if (!other || other->owner != city->owner || landmass(other) != land) continue;
		other->rally_x = static_cast<int16_t>(x);
		other->rally_y = static_cast<int16_t>(y);
	}
}

void civ3::City::zoom_to(int32_t opener) {
	City* city = this;
	civ3::game::the_interface().open_city(city, opener);
}

// Removing at index == queue_count is a no-op.
void civ3::City::queue_set(int32_t type, int32_t id, int32_t index, int32_t op) {
	City* city = this;
	if (op == cities::queue_remove) {
		if (city->queue_count == index) return;
		city->queue_count = queue_room(city->queue_count - 1);
		for (int32_t i = index; i < city->queue_count; ++i) copy_entry(city, i, i + 1);
	} else if (op == cities::queue_put) {
		city->queue[index].type = type;
		city->queue[index].id = id;
		if (index >= city->queue_count) city->queue_count = queue_room(city->queue_count + 1);
	}
}

bool civ3::City::queue_has(int32_t type, int32_t id) {
	City* city = this;
	for (int32_t k = 0; k < city->queue_count; ++k)
		if (city->queue[k].type == type && city->queue[k].id == id) return true;
	return false;
}

bool civ3::City::next_in_queue(civ3::GameState& rules_state) {
	City* city = this;
	if (city->queue_count == 0) return false;
	bool found = false;
	int32_t type = 0, id = 0;
	do {
		type = city->queue[0].type;
		id = city->queue[0].id;
		city->queue_count = queue_room(city->queue_count - 1);
		for (int32_t i = 0; i < city->queue_count; ++i) copy_entry(city, i, i + 1);
		if (type == City::improvement) found = city->can_build_improvement(rules_state, id, 1u);
		else if (type == City::unit) found = city->can_build_unit(rules_state, id, true, 1, 0u);
	} while (city->queue_count != 0 && !found);
	if (found) city->set_production(rules_state, type, id, 1u);
	return found;
}

// Appends at index == -1; inserting shifts later entries down and drops the last if full.
bool civ3::City::queue_add(int32_t type, int32_t id, int32_t index, bool insert) {
	City* city = this;
	if (index == -1) index = city->queue_count;
	if (index >= City::queue_capacity) {
		if (!insert) return false;
		index = City::queue_capacity - 1;
	} else if (index < city->queue_count) {
		if (!insert) return false;
		const int32_t last = city->queue_count >= City::queue_capacity ? City::queue_capacity - 1 : city->queue_count;
		for (int32_t k = last; k > index; --k) copy_entry(city, k, k - 1);
	}
	city->queue_count = queue_room(static_cast<int32_t>(static_cast<uint32_t>(city->queue_count) + 1));
	city->queue[index].type = type;
	city->queue[index].id = id;
	return true;
}

namespace civ3::players {

namespace {

constexpr uint32_t strategies = 20;

bool of_strategy(civ3::GameState& rules_state, int32_t type, uint32_t s) {
	return (rules_state.scenario.unit_types[type].ai_strategies & 1u << s) != 0;
}

} // namespace

} // namespace civ3::players

void civ3::Player::add_unit_strategies(civ3::GameState& rules_state, int32_t type, int32_t count) {
	Player* p = this;
	for (uint32_t s = 0; s < players::strategies; ++s)
		if (players::of_strategy(rules_state, type, s)) p->units_in_production[s] = static_cast<int16_t>(p->units_in_production[s] + count);
}

void civ3::Player::remove_unit_strategies(civ3::GameState& rules_state, int32_t type, int32_t count) {
	Player* p = this;
	for (uint32_t s = 0; s < players::strategies; ++s) {
		if (!players::of_strategy(rules_state, type, s)) continue;
		const int32_t left = static_cast<int32_t>(static_cast<uint32_t>(int32_t{p->units_in_production[s]}) - static_cast<uint32_t>(count));
		p->units_in_production[s] = static_cast<int16_t>(std::max<int32_t>(left, 0));
	}
}

uint32_t civ3::City::set_governor(uint32_t settings) {
	City* city = this;
	city->governor = settings;
	return settings;
}

uint32_t civ3::City::get_governor() {
	City* city = this;
	return city->governor;
}

uint32_t civ3::City::set_build_never(uint32_t settings) {
	City* city = this;
	city->build_never = settings;
	return settings;
}

uint32_t civ3::City::get_build_never() {
	City* city = this;
	return city->build_never;
}

uint32_t civ3::City::set_build_often(uint32_t settings) {
	City* city = this;
	city->build_often = settings;
	return settings;
}

uint32_t civ3::City::get_build_often() {
	City* city = this;
	return city->build_often;
}

