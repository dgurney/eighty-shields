// The AI city's vtable slots (City::Slot, civ3/include/civ3/game/city.h)
// that #331 hand-writes: whether it keeps a defender of a type, whether it
// has enough defenders, a polluted tile of its own, the tile it gives up
// first and its citizens' assignment, the tiles without a worker's job, its
// supported units, the rush of its unit, the wonder it takes over, the
// capture-the-flag games' flags it holds and a unit it counts; and the value
// of a tile they weigh (0x0042b670).
//
// The original reads the players' fields at their players_ globals, indexed
// by the player, as the tester keeps them. The offsets of neighbor_offset
// and the tile walk's next slot stay at their places in the original's
// frames, below which the calls go.

#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/citizen.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"

namespace {

using civ3::City;
using civ3::Field;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::UnitType;
constexpr uint32_t none = 0xFFFFFFFFu;
constexpr int32_t area_tiles = 21;
// The governor's emphases (City::governor's bits [likely]: the tile value
// weighs the yields by them), and its own management of the citizens.
constexpr uint32_t manages_citizens = 1, emphasises_food = 2, emphasises_shields = 4, emphasises_commerce = 8;
// The yields' kinds tile_yield_at takes.
constexpr int32_t food = 0, shields = 1, commerce = 2;
// The corruption of a government that takes no shields or commerce
// [guess: anarchy's], and the hurrying of one that rushes with citizens.
constexpr int32_t catastrophic = 4;
// The units count_units_at counts as defenders, of the owner's.
constexpr uint32_t defenders_filter = 3;
// The capture-the-flag games (Game::flags); the AI strategies of offence
// and defence.
constexpr uint32_t flag_games = 0x24000;
constexpr uint32_t offence_strategy = 1, defence_strategy = 2;
// The small wonder flag of larger armies (Building's builds_larger_armies).
constexpr uint32_t larger_armies = 1u << 2;
// The most swaps of a worked tile for a better one.
constexpr int32_t most_swaps = 100;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
UnitType unit_type(int32_t t) { return civ3::the_scenario().unit_types()[u32(t)]; }
civ3::biq::Government government(const City& city) {
	return civ3::the_scenario().governments()[u32(
		civ3::player(u32(city.owner())).government())];
}
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_at(int32_t x, int32_t y) {
	const Map map = civ3::the_map();
	return civ3::map::tile(map, tile_index(map, x, y));
}
// A coordinate wrapped where the map wraps that way, as the originals
// inline it.
int32_t wrapped(int32_t v, int32_t size, bool wraps) {
	if (!wraps) return v;
	return v < 0 ? plus(v, size) : v >= size ? static_cast<int32_t>(u32(v) - u32(size)) : v;
}
bool on_map(const Map& m, int32_t x, int32_t y) { return x >= 0 && x < m.width() && y >= 0 && y < m.height(); }
int32_t defenders_wanted(const City& city) {
	return static_cast<int32_t>(city.defenders_wanted());
}
int32_t defenders_here(const City& city) {
	return civ3::map::count_units_at(int32_t{city.x()}, int32_t{city.y()}, defenders_filter, 1, -1, -1);
}
bool strategy(int32_t type, uint32_t s) { return (unit_type(type).ai_strategies() & s) != 0; }

// The `k`th tile around the city (neighbor_offset into the frame's dx and
// dy), wrapped inline.
struct Around {
		uint32_t depth;
	civ3::gaddr<int32_t> dx, dy;
	void at(const City& city, int32_t k, int32_t& x, int32_t& y) const {
		const Map map = civ3::the_map();
		civ3::map::neighbor_offset(k, dx, dy);
		x = wrapped(plus(city.x(), civ3::deref(dx)), map.width(), map.wrap_flags() & Map::wraps_x);
		y = wrapped(plus(city.y(), civ3::deref(dy)), map.height(), map.wrap_flags() & Map::wraps_y);
	}
	// The same with the map's wrap_x and wrap_y called.
	void at_called(const City& city, int32_t k, int32_t& x, int32_t& y) const {
		const Map map = civ3::the_map();
		civ3::map::neighbor_offset(k, dx, dy);
		x = civ3::map::wrap_x(map, plus(city.x(), civ3::deref(dx)));
		y = civ3::map::wrap_y(map, plus(city.y(), civ3::deref(dy)));
	}
};

// The room a ship or aircraft has left: its type's capacity, one more for an
// army of a player with a larger armies' small wonder, less what it carries.
int32_t room(const Unit& u) {
	int32_t capacity = unit_type(u.type()).capacity();
	if (civ3::units::has_ability(u, UnitType::army) &&
	    civ3::players::count_wonders_with_small_flag(civ3::player(u32(u.owner())), larger_armies, City(0)) > 0)
		capacity = plus(capacity, 1);
	return static_cast<int32_t>(u32(capacity) - u32(civ3::units::carried_count(u)));
}

} // namespace

namespace civ3::cities {

// The value of a tile (x, y) the city could work, the city short of
// `food_needed` food: its food weighed only where growth needs no
// improvement (four times as much with the governor's food emphasis), its
// shields toward an order that still costs more and its commerce by the
// governor's emphases (none under a catastrophic corruption's government);
// a starving city weighs the food that covers its shortfall above all.
int32_t ai_tile_value(City city, int32_t x, int32_t y, int32_t food_needed) {
	int32_t left = static_cast<int32_t>(u32(city.yields()[City::food_surplus]) - u32(food_needed));
	if (requires_improvement_to_grow(city) == -1) left = static_cast<int32_t>(u32(left) - 2);
	const bool starving = left < 0;
	int32_t value = 0;
	if (government(city).corruption() != catastrophic) {
		if (order_cost(city) > city.shields()) {
			const int32_t w = starving ? 4 : (city.governor() & emphasises_shields) ? 0x40 : 0x10;
			value = times(tile_yield_at(city, shields, x, y), w);
		}
		const int32_t w = starving ? 1 : (city.governor() & emphasises_commerce) ? 4 : 1;
		value = plus(value, times(tile_yield_at(city, commerce, x, y), w));
	}
	const int32_t food_here = tile_yield_at(city, food, x, y);
	if (starving) {
		const int32_t over = plus(left, food_here);
		const int32_t covering = static_cast<int32_t>(u32(food_here) - u32(over < 0 ? 0 : over));
		const int32_t emphasis = (city.governor() & emphasises_food) == emphasises_food ? 4 : 1;
		const int32_t growth = requires_improvement_to_grow(city) == -1 ? 4 : 0;
		return plus(times(times(growth, static_cast<int32_t>(u32(food_here) - u32(covering))), emphasis),
		            plus(times(covering, 16), value));
	}
	const int32_t emphasis = (city.governor() & emphasises_food) == emphasises_food ? 4 : 1;
	const int32_t growth = requires_improvement_to_grow(city) == -1 ? 4 : 0;
	return plus(value, times(times(growth, emphasis), food_here));
}

// Slot ai_keeps: whether a defender of `type` stays in it: where it has no
// more defenders than it wants, or nothing better to build, yes; for a type
// of less defence than its best, no; else whether its defensive units on its
// tile not escorting and as strong as the best are no more than it wants.
bool ai_keeps(City city, int32_t type) {
	civ3::storage_t<int32_t> walk_storage{};
	const units::Stack walk{civ3::local_view<int32_t>(walk_storage).ptr()};
	if (defenders_here(city) <= defenders_wanted(city)) return true;
	const int32_t best = static_cast<int32_t>(city.best_defender(0, 0));
	if (best == -1) return true;
	if (unit_type(type).defence() < unit_type(best).defence()) return false;
	int32_t strong = 0;
	const Map map = the_map();
	if (on_map(map, city.x(), city.y())) {
		const IdList units = the_unit_list();
		for (int32_t id = walk.first(tile_at(city.x(), city.y())); id != -1; id = walk.after()) {
			const Unit u = find_unit(units, id);
			if (!u || !strategy(u.type(), defence_strategy)) continue;
			if (units::escortee(u) != -1) continue;
			if (units::defence_strength(u) >= unit_type(best).defence()) ++strong;
		}
	}
	return strong <= defenders_wanted(city);
}

// Slot method_2c: whether its defenders reach what it wants (with an enemy
// near, at least 2), else one fewer (at least 2).
bool ai_enough_defenders(City city) {
	const Player owner = player(city.owner());
	const bool enemy = static_cast<uint8_t>(civ3::players::find_enemy_near(owner, u32(int32_t{city.x()}), u32(int32_t{city.y()}), true, true, false, false, false, 0x31, gaddr<int32_t>(nullptr))) != 0;
	int32_t need;
	if (enemy) {
		need = defenders_wanted(city) < 2 ? 2 : defenders_wanted(city);
	} else {
		need = defenders_wanted(city) - 1 < 2 ? 2 : defenders_wanted(city) - 1;
	}
	return defenders_here(city) >= need;
}

// Slot method_30: whether a tile of its area that it controls has pollution
// or craters (none for player 0, the slot's argument).
bool ai_has_polluted_tile(City city) {
	civ3::storage_t<int32_t> around_value{};
	constexpr uint32_t depth = 0x1c;
	civ3::storage_t<int32_t> around_storage{};
	const Around around{depth, civ3::local_view<int32_t>(around_storage).ptr(), civ3::local_view<int32_t>(around_value).ptr()};
	const Map map = the_map();
	for (int32_t k = 1; k < area_tiles; ++k) {
		int32_t x, y;
		around.at(city, k, x, y);
		if (!on_map(map, x, y)) continue;
		if (!controls_tile(city, k, true)) continue;
		if (static_cast<uint8_t>(tile_at(x, y).has_pollution_or_craters(0))) return true;
	}
	return false;
}

// Slot worst_worked_tile: of the tiles in its area, the one of the least
// value for its own food (ai_tile_value), or 0.
int32_t worst_worked_tile(City city) {
	civ3::storage_t<int32_t> around_value{};
	constexpr uint32_t depth = 0x20;
	civ3::storage_t<int32_t> around_storage{};
	const Around around{depth, civ3::local_view<int32_t>(around_storage).ptr(), civ3::local_view<int32_t>(around_value).ptr()};
	const Map map = the_map();
	int32_t least = 9999, chosen = 0;
	for (int32_t k = 1; k < area_tiles; ++k) {
		int32_t x, y;
		around.at(city, k, x, y);
		if (!on_map(map, x, y)) continue;
		if (tile_at(x, y).city_area() != city.id()) continue;
		const int32_t v = ai_tile_value(city, x, y, tile_yield_at(city, food, x, y));
		if (v < least) {
			least = v;
			chosen = k;
		}
	}
	return chosen;
}

// Slot assign_citizens (`keep`): its citizens put to work anew. Unless a
// person's city not under the governor's management keeps them, its
// specialists go back and every tile it works is given up, else those it
// no longer controls; its idle citizens work the best free tiles it controls
// (ai_tile_value). A managed city then makes entertainers while it has more
// unhappy citizens than happy, and swaps its worst worked tile for a
// better free one, up to 100 times. Idle citizens left are made specialists
// of the most luxury, science and tax that its owner's techs allow, science
// or tax first by what its research wants, or of none.
void assign_citizens(City city, uint32_t keep) {
	civ3::storage_t<int32_t> called_value{};
	civ3::storage_t<int32_t> inlined_value{};
	constexpr uint32_t depth = 0x30;

	civ3::storage_t<int32_t> called_storage{};
	const Around called{depth, civ3::local_view<int32_t>(called_storage).ptr(), civ3::local_view<int32_t>(called_value).ptr()};
	civ3::storage_t<int32_t> inlined_storage{};
	const Around inlined{depth, civ3::local_view<int32_t>(inlined_storage).ptr(), civ3::local_view<int32_t>(inlined_value).ptr()};
	const int32_t own = city.owner();
	const Map map = the_map();
	const Player p = player(u32(own));
	const bool human = (the_game().human_players() & (1u << (u32(civ3::player(u32(own)).id()) & 31))) != 0;
	const bool managed = !human || static_cast<uint8_t>(keep) || (city.governor() & manages_citizens) == manages_citizens;
	// Whether its specialists should bring science before tax.
	bool science = false;
	const int32_t research = civ3::player(u32(own)).research();
	if (research != civ3::the_scenario().tech_count() && p.tax_rate() > p.science_rate()) {
		const int32_t least = civ3::the_scenario().rules().min_research_turns();
		science = players::research_turns(p, research, false) > least;
	}
	if (human) {
		if (science) {
			if (civ3::player(u32(own)).science_rate() == 0) science = false;
		} else if (civ3::player(u32(own)).tax_rate() == 0) {
			science = true;
		}
	}
	if (managed) reset_specialists(city, city.population().specialists(), -1);
	for (int32_t k = 1; k < area_tiles; ++k) {
		if (!managed && controls_tile(city, k, true)) continue;
		int32_t x, y;
		called.at_called(city, k, x, y);
		if (!map::in_bounds(map, x, y)) continue;
		if (tile_at(x, y).city_area() == city.id()) stop_working_tile(city, k);
	}
	// The free tile it controls of the most value, or 0.
	const auto best_free = [&](const Around& around, bool call_wraps) {
		int32_t most = 0, chosen = 0;
		for (int32_t k = 1; k < area_tiles; ++k) {
			int32_t x, y;
			if (call_wraps) {
				around.at_called(city, k, x, y);
			} else {
				around.at(city, k, x, y);
			}
			if (!on_map(map, x, y) || tile_at(x, y).city_area() != -1) continue;
			if (!controls_tile(city, k, true)) continue;
			const int32_t v = ai_tile_value(city, x, y, 0);
			if (v > most) {
				most = v;
				chosen = k;
			}
		}
		return chosen;
	};
	while (idle_workers(city) > 0) {
		const int32_t k = best_free(inlined, true);
		if (k == 0) break;
		start_working_tile(city, k);
	}
	if (managed) {
		const auto entertainer = static_cast<uint32_t>(civ3::cities::best_specialist(city, 0));
		const auto moods = [&](int32_t m) { return citizens_in_mood(city, m); };
		for (;;) {
			const int32_t unhappy = moods(Citizen::unhappy);
			if (moods(Citizen::happy) >= unhappy) break;
			if (!static_cast<uint32_t>(civ3::cities::add_specialists(city, 1, false, static_cast<int32_t>(entertainer)))) break;
		}
		for (int32_t swaps = 0;;) {
			++swaps;
			const auto worst = static_cast<int32_t>(city.worst_worked_tile());
			if (worst == 0) break;
			const int32_t better = best_free(inlined, false);
			if (better == 0) break;
			int32_t bx, by, wx, wy;
			inlined.at(city, better, bx, by);
			inlined.at(city, worst, wx, wy);
			const int32_t gain = ai_tile_value(city, bx, by, tile_yield_at(city, food, wx, wy));
			const int32_t kept = ai_tile_value(city, wx, wy, tile_yield_at(city, food, wx, wy));
			if (gain <= kept) break;
			stop_working_tile(city, worst);
			start_working_tile(city, better);
			if (swaps >= most_swaps) break;
		}
	}
	while (idle_workers(city) > 0) {
		int32_t most = 0, chosen = -1;
		for (int32_t k = 0; k < the_scenario().citizen_count(); ++k) {
			const auto z = civ3::the_scenario().citizens()[u32(k)];
			if (!players::has_tech(p, z.required_tech())) continue;
			const int32_t first = science ? z.research() : z.tax(), second = science ? z.tax() : z.research();
			const int32_t v = plus(z.luxury(), times(plus(second, times(first, 2)), 2));
			if (v > most) {
				most = v;
				chosen = k;
			}
		}
		if (chosen < 0) {
			add_specialists(city, idle_workers(city), true, -1);
			return;
		}
		civ3::cities::add_specialists(city, 1, true, chosen);
	}
}

// Slot method_44 (`exact`): the tiles of its area on its landmass and in its
// owner's territory where its slot instruct_worker finds no job.
int32_t ai_tiles_without_jobs(City city, uint32_t exact) {
	civ3::storage_t<int32_t> around_value{};
	constexpr uint32_t depth = 0x28;
	civ3::storage_t<int32_t> around_storage{};
	const Around around{depth, civ3::local_view<int32_t>(around_storage).ptr(), civ3::local_view<int32_t>(around_value).ptr()};
	const Map map = the_map();
	const int16_t land = tile_at(city.x(), city.y()).get_landmass();
	int32_t count = 0;
	for (int32_t k = 1; k < area_tiles; ++k) {
		int32_t x, y;
		around.at(city, k, x, y);
		if (!on_map(map, x, y)) continue;
		if (tile_at(x, y).get_landmass() != land) continue;
		const auto territory = static_cast<uint8_t>(tile_at(x, y).get_territory());
		if (territory != city.owner()) continue;
		if (!static_cast<uint32_t>(city.instruct_worker(x, y, exact, Unit::none()))) ++count;
	}
	return count;
}

// Slot supported_units: its owner's units of its id's ai_city.
int32_t supported_units(City city) {
	const IdList units = the_unit_list();
	int32_t n = 0;
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit u = find_unit(units, i);
		if (u && u.owner() == int32_t{city.owner()} && u.ai_city() == city.id()) ++n;
	}
	return n;
}

// Slot method_4c: an improvement order of no wonder, small wonder or
// spaceship part, or another kind's, chosen anew (slot ai_set_production); then a unit of
// offence or defence with shields toward it rushed (reason 8) where it
// takes more than 2 turns, if its government hurries with citizens that
// half its size covers or with gold above sixteen per city and a thousand
// over its treasury-interest wonders.
void ai_rush_unit(City city) {
	CityOrderLayout storage{};
	const CityOrder order = local_view<CityOrder>(storage);
	const auto type = order.type().ptr(), id = order.id().ptr();
	get_order(city, type, id);
	if (civ3::deref(type) != City::improvement || [&] {
		    const auto b = civ3::the_scenario().buildings()[u32(civ3::deref(id))];
		    const uint32_t kinds = b.characteristics();
		    return (kinds & biq::Building::wonder) != biq::Building::wonder &&
		           (kinds & biq::Building::small_wonder) != biq::Building::small_wonder && b.spaceship_part() == -1;
	    }())
		city.ai_set_production(0);
	if (shields_toward_order(city) <= 0) return;
	if (city.order().type() != City::unit) return;
	if (!strategy(city.order().id(), offence_strategy) && !strategy(city.order().id(), defence_strategy)) return;
	const int32_t hurrying = government(city).hurrying();
	if (hurrying == biq::Government::forced_labor &&
	    hurry_citizens(city, 0) > city.population().size() / 2)
		return;
	if (government(city).hurrying() == biq::Government::paid) {
		const Player p = player(city.owner());
		int32_t reserve = static_cast<int32_t>(u32(civ3::player(u32(city.owner())).city_count()) << 4);
		const int32_t wonders = players::count_wonders_with_small_flag(p, biq::Building::treasury_interest, City(0));
		if (wonders > 0) reserve = plus(reserve, 1000 / wonders);
		if (plus(p.gold_rest(), p.gold_key()) <= reserve) return;
	}
	if (order_turns(city, city.order().ptr(), true) > 2) hurry(city, 8);
}

// Slot method_54: the wonder order of another city of its owner's with
// fewer shields toward it than this city has, that this city can build, of
// the greatest cost, taken over (that city then chooses anew through its
// slot method_54); a reducer of corruption only where this city is no
// nearer the capital than that one [likely: the forbidden palace's spread].
// Without a capital or such an order, the costliest it can build where it
// has eight turns' shields toward its order, else the AI's choice.
void ai_take_wonder(City city) {
	civ3::storage_t<int32_t> id_storage{};
	civ3::storage_t<int32_t> type_storage{};
	const gaddr<int32_t> type = civ3::local_view<int32_t>(type_storage).ptr(), id = civ3::local_view<int32_t>(id_storage).ptr();
	const IdList cities = the_city_list();
	const Map map = the_map();
	const City capital(cities.object(civ3::player(u32(city.owner())).capital()).as<City>());
	City chosen(0);
	int32_t most = 0;
	if (capital && cities.last() >= 0) {
		for (int32_t i = 0; i <= cities.last(); ++i) {
			const City other(cities.object(i).as<City>());
			if (!other || other.owner() != city.owner()) continue;
			if (shields_toward_order(other) >= shields_toward_order(city)) continue;
			get_order(other, type, id);
			if (civ3::deref(type) != City::improvement) continue;
			const int32_t b = civ3::deref(id);
			const auto bldg = civ3::the_scenario().buildings()[u32(b)];
			const uint32_t kinds = bldg.characteristics();
			if ((kinds & biq::Building::wonder) != biq::Building::wonder &&
			    (kinds & biq::Building::small_wonder) != biq::Building::small_wonder)
				continue;
			if (bldg.small_wonder_flags() & biq::Building::reduces_corruption) {
				const auto absolute = [](int32_t v) { return v < 0 ? -v : v; };
				int32_t dx = absolute(static_cast<int32_t>(u32(int32_t{other.x()}) - u32(int32_t{capital.x()})));
				if ((map.wrap_flags() & Map::wraps_x) && dx > map.width() / 2) dx = static_cast<int32_t>(u32(map.width()) - u32(dx));
				dx = absolute(dx);
				const int32_t dy = absolute(map::distance_y(map, int32_t{other.y()}, int32_t{capital.y()}));
				const int32_t longer = dx > dy ? dx : dy, shorter = dx > dy ? dy : dx;
				const int32_t to_city = map::distance(map, int32_t{city.x()}, int32_t{city.y()}, int32_t{capital.x()}, int32_t{capital.y()});
				const int32_t to_other = longer - ((dx + dy) / 2 - shorter + 1) / 2;
				if (to_city < to_other) continue;
			}
			if (!can_build_improvement(city, b, 0u)) continue;
			if (bldg.cost() > most) {
				most = bldg.cost();
				chosen = other;
			}
		}
	}
	if (chosen) {
		civ3::deref(type) = chosen.order().type();
		civ3::deref(id) = chosen.order().id();
		set_production(city, chosen.order().type().get(), chosen.order().id().get(), 0u);
		chosen.take_wonder();
		return;
	}
	const int32_t net = city.yields()[City::shields_net];
	const int32_t turns_of = net < 1 ? 1 : net;
	if (shields_toward_order(city) >= times(turns_of, 8)) {
		city.build_costliest();
	} else {
		city.ai_set_production(0);
	}
}

// Slot method_6c (`unit`, or none for `type`'s): whether the AI counts it: a
// land unit that captures no one, can rescue none and can defend, of
// offence or defence (for a type, one of defence above 0); a ship or an
// aircraft with room left (for a type, of a capacity above 0).
bool ai_counts_unit(City, Unit u, int32_t type) {
	const UnitType t = unit_type(u ? u.type().get() : type);
	const int32_t cls = t.unit_class();
	if (cls == UnitType::sea || cls == UnitType::air) {
		if (!u) return t.capacity() > 0;
		if (room(u) < 0) return false;
		return static_cast<int32_t>(u32(units::capacity(u)) - u32(units::carried_count(u))) > 0;
	}
	if (cls != UnitType::land) return false;
	if (u) {
		if (u.captive_race() != -1) return false;
		if (units::can_rescue_captive(u)) return false;
		if (units::defence_strength(u) <= 0) return false;
		return strategy(u.type(), offence_strategy) || strategy(u.type(), defence_strategy);
	}
	if (t.defence() <= 0) return false;
	return strategy(type, offence_strategy) || strategy(type, defence_strategy);
}

// Slot method_68 (`flags`, `holds`, `ships`): in a capture-the-flag game, a
// city other than its owner's capital counts its flag units into `flags`;
// off the capital's landmass, whether its land units with captives
// outnumber the room on its ships and aircraft and on its owner's ships of
// room within 169 tiles of it (`ships`); whether it has flag units and no
// fewer than its land units the AI counts, the ships enough (`holds`).
// Whether either is so.
bool ai_flags(City city, gaddr<int32_t> flags, gaddr<uint8_t> holds, gaddr<uint8_t> ships) {
	civ3::storage_t<int32_t> around_value{};
	constexpr uint32_t depth = 0x2c, tiles_around = 0xa9;

	civ3::storage_t<int32_t> walk_storage{};
	const units::Stack walk{civ3::local_view<int32_t>(walk_storage).ptr()};
	civ3::storage_t<int32_t> around_storage{};
	const Around around{depth, civ3::local_view<int32_t>(around_storage).ptr(), civ3::local_view<int32_t>(around_value).ptr()};
	civ3::deref(ships) = 0;
	civ3::deref(holds) = 0;
	civ3::deref(flags) = 0;
	if (!(the_game().flags() & flag_games)) return false;
	if (city.id() == civ3::player(u32(city.owner())).capital()) return false;
	const Map map = the_map();
	int32_t carried = 0, captors = 0, counted = 0;
	const int16_t land = tile_at(city.x(), city.y()).get_landmass();
	const bool away = players::capital_landmass(player(city.owner())) != land;
	const IdList units = the_unit_list();
	const auto counts = [&](const Unit& u) {
		return city.counts_unit(u, static_cast<int32_t>(none)) != 0;
	};
	if (map::in_bounds(map, int32_t{city.x()}, int32_t{city.y()})) {
		for (int32_t id = walk.first(tile_at(city.x(), city.y())); id != -1; id = walk.after()) {
			const Unit u = find_unit(units, id);
			if (!u) continue;
			const int32_t cls = unit_type(u.type()).unit_class();
			if (units::has_ability(u, UnitType::flag_unit)) {
				civ3::deref(flags) = plus(civ3::deref(flags), 1);
			} else if (cls == UnitType::sea || cls == UnitType::air) {
				if (away && counts(u)) ++carried;
			} else {
				if (u.captive_race() != -1) ++captors;
				if (counts(u)) ++counted;
			}
		}
	}
	bool short_of_ships = false;
	if (away && captors > carried) {
		for (int32_t k = 0; k < static_cast<int32_t>(tiles_around) && carried < captors; ++k) {
			map::neighbor_offset(k, around.dx, around.dy);
			const int32_t x = map::wrap_x(map, plus(city.x(), civ3::deref(around.dx)));
			const int32_t y = wrapped(plus(city.y(), civ3::deref(around.dy)), map.height(), map.wrap_flags() & Map::wraps_y);
			if (!map::in_bounds(map, x, y)) continue;
			for (int32_t id = walk.first(tile_at(x, y)); id != -1; id = walk.after()) {
				const Unit u = find_unit(units, id);
				if (!u || unit_type(u.type()).unit_class() == UnitType::land || u.owner() != int32_t{city.owner()}) continue;
				if (room(u) < 0) continue;
				if (room(u) > 0 && ++carried >= captors) break;
			}
		}
		short_of_ships = carried < captors;
	}
	civ3::deref(ships) = short_of_ships ? 1 : 0;
	const int32_t held = civ3::deref(flags);
	const bool holding = counted <= held && held > 0 && !(short_of_ships && carried < captors);
	civ3::deref(holds) = holding ? 1 : 0;
	return short_of_ships || holding;
}

} // namespace civ3::cities

