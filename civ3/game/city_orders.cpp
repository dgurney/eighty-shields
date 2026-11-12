// A city's order (civ3/include/civ3/game/city.h): what it builds, its cost,
// the shields toward it and the turns it takes, and the city screen opened
// on the city.

#include "civ3/game/city.h"
#include "civ3/game/player.h"
#include "civ3/override.h"
#include "civ3/ui/city_form.h"

CIV3_RECOMPILED(player_improvement_cost);
CIV3_RECOMPILED(player_unit_cost);

namespace {

using civ3::City;
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t at_least_0(int32_t v) { return v < 0 ? 0 : v; }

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

void zoom_to(rc::Cpu& c, City city, int32_t opener) {
	direct<ui::city_form_show>(c, CityForm(c, globals::city_form), city.addr, opener);
}

} // namespace civ3::cities

CIV3_ADAPTER(city_get_order, civ3::cities::get_order);
CIV3_ADAPTER(city_order_extra_shields, civ3::cities::order_extra_shields);
CIV3_ADAPTER(city_shields_toward_order, civ3::cities::shields_toward_order);
CIV3_ADAPTER(city_order_cost, civ3::cities::order_cost);
CIV3_ADAPTER(city_order_turns, civ3::cities::order_turns);
CIV3_ADAPTER(city_zoom_to, civ3::cities::zoom_to);
