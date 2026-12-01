// AI city vtable slots (City::Slot, civ3/include/civ3/game/city.h):
// whether it keeps a defender of a type, whether it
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

#include "civ3/globals.h"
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
#include "civ3/exe_names.h"
#include "civ3/game/state.h"

namespace {

using civ3::City;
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

civ3::biq::Government* government(civ3::GameState& rules_state, City* city) {
	return &rules_state.scenario.governments[
		civ3::player(rules_state, city->owner)->government];
}
// A coordinate wrapped where the map wraps that way, as the originals
// inline it.
int32_t defenders_wanted(civ3::GameState& rules_state, City* city) {
	return static_cast<int32_t>(city->defenders_wanted(rules_state));
}
int32_t defenders_here(civ3::GameState& rules_state, City* city) {
	return civ3::map::count_units_at(rules_state, int32_t{city->x}, int32_t{city->y}, defenders_filter, 1, -1, -1);
}
bool strategy(civ3::GameState& rules_state, int32_t type, uint32_t s) { return (civ3::scenario::unit_type(rules_state, type)->ai_strategies & s) != 0; }

// The `k`th tile around the city (neighbor_offset into the frame's dx and
// dy), wrapped inline.
struct Around {
		uint32_t depth;
	int32_t* dx, *dy;
	void at(civ3::GameState& rules_state, City* city, int32_t k, int32_t& x, int32_t& y) const {
		Map* map = &rules_state.scenario.map;
		civ3::map::neighbor_offset(k, dx, dy);
		x = civ3::map::wrap_coord(city->x + (*dx), map->width, map->wrap_flags & Map::wraps_x);
		y = civ3::map::wrap_coord(city->y + (*dy), map->height, map->wrap_flags & Map::wraps_y);
	}
	// The same with the map's wrap_x and wrap_y called.
	void at_called(civ3::GameState& rules_state, City* city, int32_t k, int32_t& x, int32_t& y) const {
		Map* map = &rules_state.scenario.map;
		civ3::map::neighbor_offset(k, dx, dy);
		x = map->wrap_x(city->x + (*dx));
		y = map->wrap_y(city->y + (*dy));
	}
};

// The room a ship or aircraft has left: its type's capacity, one more for an
// army of a player with a larger armies' small wonder, less what it carries.
int32_t room(civ3::GameState& rules_state, Unit* u) {
	int32_t capacity = civ3::scenario::unit_type(rules_state, u->type)->capacity;
	if (u->has_ability(rules_state, UnitType::army) &&
	    civ3::player(rules_state, u->owner)->count_wonders_with_small_flag(rules_state, larger_armies, nullptr) > 0)
		capacity = capacity + 1;
	return static_cast<int32_t>(static_cast<uint32_t>(capacity) - static_cast<uint32_t>(u->carried_count(rules_state)));
}

} // namespace

// The value of a tile (x, y) the city could work, the city short of
// `food_needed` food: its food weighed only where growth needs no
// improvement (four times as much with the governor's food emphasis), its
// shields toward an order that still costs more and its commerce by the
// governor's emphases (none under a catastrophic corruption's government);
// a starving city weighs the food that covers its shortfall above all.
int32_t civ3::City::ai_tile_value(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t food_needed) {
	City* city = this;
	int32_t left = static_cast<int32_t>(static_cast<uint32_t>(city->yields[City::food_surplus]) - static_cast<uint32_t>(food_needed));
	if (city->requires_improvement_to_grow(rules_state) == -1) left = static_cast<int32_t>(static_cast<uint32_t>(left) - 2);
	const bool starving = left < 0;
	int32_t value = 0;
	if (government(rules_state, city)->corruption != catastrophic) {
		if (city->order_cost(rules_state) > city->shields) {
			const int32_t w = starving ? 4 : (city->governor & emphasises_shields) ? 0x40 : 0x10;
			value = city->tile_yield_at(rules_state, ::shields, x, y) * w;
		}
		const int32_t w = starving ? 1 : (city->governor & emphasises_commerce) ? 4 : 1;
		value = value + city->tile_yield_at(rules_state, ::commerce, x, y) * w;
	}
	const int32_t food_here = city->tile_yield_at(rules_state, ::food, x, y);
	if (starving) {
		const int32_t over = left + food_here;
		const int32_t covering = static_cast<int32_t>(static_cast<uint32_t>(food_here) - static_cast<uint32_t>(over < 0 ? 0 : over));
		const int32_t emphasis = (city->governor & emphasises_food) == emphasises_food ? 4 : 1;
		const int32_t growth = city->requires_improvement_to_grow(rules_state) == -1 ? 4 : 0;
		return growth * (static_cast<int32_t>(static_cast<uint32_t>(food_here) - static_cast<uint32_t>(covering))) * emphasis + covering * 16 + value;
	}
	const int32_t emphasis = (city->governor & emphasises_food) == emphasises_food ? 4 : 1;
	const int32_t growth = city->requires_improvement_to_grow(rules_state) == -1 ? 4 : 0;
	return value + growth * emphasis * food_here;
}

// Slot ai_keeps: whether a defender of `type` stays in it: where it has no
// more defenders than it wants, or nothing better to build, yes; for a type
// of less defence than its best, no; else whether its defensive units on its
// tile not escorting and as strong as the best are no more than it wants.
uint8_t civ3::City::keeps_defender(civ3::GameState& rules_state, int32_t type) {
	City* city = this;
	int32_t walk_storage{};
	const units::Stack walk{&walk_storage};
	if (defenders_here(rules_state, city) <= ::defenders_wanted(rules_state, city)) return true;
	const int32_t best = static_cast<int32_t>(city->best_defender(rules_state, 0, 0));
	if (best == -1) return true;
	if (civ3::scenario::unit_type(rules_state, type)->defence < civ3::scenario::unit_type(rules_state, best)->defence) return false;
	int32_t strong = 0;
	Map* map = &rules_state.scenario.map;
	if (map->in_bounds(city->x, city->y)) {
		IdList* units = &rules_state.unit_list;
		for (int32_t id = walk.first(rules_state, civ3::map::tile_at(rules_state, city->x, city->y)); id != -1; id = walk.after(rules_state)) {
			Unit* u = find_unit(units, id);
			if (!u || !strategy(rules_state, u->type, defence_strategy)) continue;
			if (u->escorted_unit() != -1) continue;
			if (u->defence_strength(rules_state) >= civ3::scenario::unit_type(rules_state, best)->defence) ++strong;
		}
	}
	return strong <= ::defenders_wanted(rules_state, city);
}

// Slot method_2c: whether its defenders reach what it wants (with an enemy
// near, at least 2), else one fewer (at least 2).
uint8_t civ3::City::enough_defenders(civ3::GameState& rules_state) {
	City* city = this;
	Player* owner = player(rules_state, city->owner);
	const bool enemy = static_cast<uint8_t>(owner->find_enemy_near(rules_state, static_cast<uint32_t>(int32_t{city->x}), static_cast<uint32_t>(int32_t{city->y}), true, true, false, false, false, 0x31, static_cast<int32_t*>(nullptr))) != 0;
	int32_t need;
	if (enemy) {
		need = ::defenders_wanted(rules_state, city) < 2 ? 2 : ::defenders_wanted(rules_state, city);
	} else {
		need = ::defenders_wanted(rules_state, city) - 1 < 2 ? 2 : ::defenders_wanted(rules_state, city) - 1;
	}
	return defenders_here(rules_state, city) >= need;
}

// Slot method_30: whether a tile of its area that it controls has pollution
// or craters (none for player 0, the slot's argument).
uint8_t civ3::City::has_polluted_tile(civ3::GameState& rules_state) {
	City* city = this;
	int32_t around_value{};
	constexpr uint32_t depth = 0x1c;
	int32_t around_storage{};
	const Around around{depth, &around_storage, &around_value};
	Map* map = &rules_state.scenario.map;
	for (int32_t k = 1; k < area_tiles; ++k) {
		int32_t x, y;
		around.at(rules_state, city, k, x, y);
		if (!map->in_bounds(x, y)) continue;
		if (!city->controls_tile(rules_state, k, true)) continue;
		if (static_cast<uint8_t>(civ3::map::tile_at(rules_state, x, y)->has_pollution_or_craters(0))) return true;
	}
	return false;
}

// Slot worst_worked_tile: of the tiles in its area, the one of the least
// value for its own food (ai_tile_value), or 0.
int32_t civ3::City::worst_worked_tile(civ3::GameState& rules_state) {
	City* city = this;
	int32_t around_value{};
	constexpr uint32_t depth = 0x20;
	int32_t around_storage{};
	const Around around{depth, &around_storage, &around_value};
	Map* map = &rules_state.scenario.map;
	int32_t least = 9999, chosen = 0;
	for (int32_t k = 1; k < area_tiles; ++k) {
		int32_t x, y;
		around.at(rules_state, city, k, x, y);
		if (!map->in_bounds(x, y)) continue;
		if (civ3::map::tile_at(rules_state, x, y)->city_area != city->id) continue;
		const int32_t v = city->ai_tile_value(rules_state, x, y, city->tile_yield_at(rules_state, ::food, x, y));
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
void civ3::City::assign_citizens(civ3::GameState& rules_state, uint32_t keep) {
	City* city = this;
	int32_t called_value{};
	int32_t inlined_value{};
	constexpr uint32_t depth = 0x30;

	int32_t called_storage{};
	const Around called{depth, &called_storage, &called_value};
	int32_t inlined_storage{};
	const Around inlined{depth, &inlined_storage, &inlined_value};
	const int32_t own = city->owner;
	Map* map = &rules_state.scenario.map;
	Player* p = player(rules_state, own);
	const bool human = (rules_state.game.human_players & (1u << (static_cast<uint32_t>(civ3::player(rules_state, own)->id) & 31))) != 0;
	const bool managed = !human || static_cast<uint8_t>(keep) || (city->governor & manages_citizens) == manages_citizens;
	// Whether its specialists should bring science before tax.
	bool science = false;
	const int32_t research = civ3::player(rules_state, own)->research;
	if (research != rules_state.scenario.tech_count && p->tax_rate > p->science_rate) {
		const int32_t least = rules_state.scenario.rules.min_research_turns;
		science = p->turns_to_research(rules_state, research, false) > least;
	}
	if (human) {
		if (science) {
			if (civ3::player(rules_state, own)->science_rate == 0) science = false;
		} else if (civ3::player(rules_state, own)->tax_rate == 0) {
			science = true;
		}
	}
	if (managed) city->reset_specialists(rules_state, city->population.specialists, -1);
	for (int32_t k = 1; k < area_tiles; ++k) {
		if (!managed && city->controls_tile(rules_state, k, true)) continue;
		int32_t x, y;
		called.at_called(rules_state, city, k, x, y);
		if (!map->in_bounds(x, y)) continue;
		if (civ3::map::tile_at(rules_state, x, y)->city_area == city->id) city->stop_working_tile(rules_state, k);
	}
	// The free tile it controls of the most value, or 0.
	const auto best_free = [&](const Around& around, bool call_wraps) {
		int32_t most = 0, chosen = 0;
		for (int32_t k = 1; k < area_tiles; ++k) {
			int32_t x, y;
			if (call_wraps) {
				around.at_called(rules_state, city, k, x, y);
			} else {
				around.at(rules_state, city, k, x, y);
			}
			if (!map->in_bounds(x, y) || civ3::map::tile_at(rules_state, x, y)->city_area != -1) continue;
			if (!city->controls_tile(rules_state, k, true)) continue;
			const int32_t v = city->ai_tile_value(rules_state, x, y, 0);
			if (v > most) {
				most = v;
				chosen = k;
			}
		}
		return chosen;
	};
	while (city->idle_workers(rules_state) > 0) {
		const int32_t k = best_free(inlined, true);
		if (k == 0) break;
		city->start_working_tile(rules_state, k);
	}
	if (managed) {
		const auto entertainer = static_cast<uint32_t>(city->best_specialist(rules_state, 0));
		const auto moods = [&](int32_t m) { return city->citizens_in_mood(m); };
		for (;;) {
			const int32_t unhappy = moods(Citizen::unhappy);
			if (moods(Citizen::happy) >= unhappy) break;
			if (!static_cast<uint32_t>(city->add_specialists(rules_state, 1, false, static_cast<int32_t>(entertainer)))) break;
		}
		for (int32_t swaps = 0;;) {
			++swaps;
			const auto worst = static_cast<int32_t>(city->worst_worked_tile(rules_state));
			if (worst == 0) break;
			const int32_t better = best_free(inlined, false);
			if (better == 0) break;
			int32_t bx, by, wx, wy;
			inlined.at(rules_state, city, better, bx, by);
			inlined.at(rules_state, city, worst, wx, wy);
			const int32_t gain = city->ai_tile_value(rules_state, bx, by, city->tile_yield_at(rules_state, ::food, wx, wy));
			const int32_t kept = city->ai_tile_value(rules_state, wx, wy, city->tile_yield_at(rules_state, ::food, wx, wy));
			if (gain <= kept) break;
			city->stop_working_tile(rules_state, worst);
			city->start_working_tile(rules_state, better);
			if (swaps >= most_swaps) break;
		}
	}
	while (city->idle_workers(rules_state) > 0) {
		int32_t most = 0, chosen = -1;
		for (int32_t k = 0; k < rules_state.scenario.citizen_count; ++k) {
			auto& z = rules_state.scenario.citizens[k];
			if (!p->has_tech(rules_state, z.required_tech)) continue;
			const int32_t first = science ? z.research : z.tax, second = science ? z.tax : z.research;
			const int32_t v = z.luxury + (second + first * 2) * 2;
			if (v > most) {
				most = v;
				chosen = k;
			}
		}
		if (chosen < 0) {
			city->add_specialists(rules_state, city->idle_workers(rules_state), true, -1);
			return;
		}
		city->add_specialists(rules_state, 1, true, chosen);
	}
}

// Slot method_44 (`exact`): the tiles of its area on its landmass and in its
// owner's territory where its slot instruct_worker finds no job.
int32_t civ3::City::tiles_without_jobs(civ3::GameState& rules_state, uint32_t exact) {
	City* city = this;
	int32_t around_value{};
	constexpr uint32_t depth = 0x28;
	int32_t around_storage{};
	const Around around{depth, &around_storage, &around_value};
	Map* map = &rules_state.scenario.map;
	const int16_t land = civ3::map::tile_at(rules_state, city->x, city->y)->get_landmass();
	int32_t count = 0;
	for (int32_t k = 1; k < area_tiles; ++k) {
		int32_t x, y;
		around.at(rules_state, city, k, x, y);
		if (!map->in_bounds(x, y)) continue;
		if (civ3::map::tile_at(rules_state, x, y)->get_landmass() != land) continue;
		const auto territory = static_cast<uint8_t>(civ3::map::tile_at(rules_state, x, y)->get_territory());
		if (territory != city->owner) continue;
		if (!static_cast<uint32_t>(city->instruct_worker(rules_state, x, y, exact, nullptr))) ++count;
	}
	return count;
}

// Slot supported_units: its owner's units of its id's ai_city.
int32_t civ3::City::supported_units(civ3::GameState& rules_state) {
	City* city = this;
	IdList* units = &rules_state.unit_list;
	int32_t n = 0;
	for (int32_t i = 0; i <= units->last; ++i) {
		Unit* u = find_unit(units, i);
		if (u && u->owner == int32_t{city->owner} && u->ai_city == city->id) ++n;
	}
	return n;
}

// Slot method_4c: an improvement order of no wonder, small wonder or
// spaceship part, or another kind's, chosen anew (slot ai_set_production); then a unit of
// offence or defence with shields toward it rushed (reason 8) where it
// takes more than 2 turns, if its government hurries with citizens that
// half its size covers or with gold above sixteen per city and a thousand
// over its treasury-interest wonders.
void civ3::City::rush_unit(civ3::GameState& rules_state) {
	City* city = this;
	CityOrder storage{};
	CityOrder* order = &storage;
	const auto type = &order->type, id = &order->id;
	city->get_order(type, id);
	if (*type != City::improvement || [&] {
		    auto& b = rules_state.scenario.buildings[*id];
		    const uint32_t kinds = b.characteristics;
		    return (kinds & biq::Building::wonder) != biq::Building::wonder &&
		           (kinds & biq::Building::small_wonder) != biq::Building::small_wonder && b.spaceship_part == -1;
	    }())
		city->ai_set_production(rules_state, 0);
	if (city->shields_toward_order() <= 0) return;
	if (city->order.type != City::unit) return;
	if (!strategy(rules_state, city->order.id, offence_strategy) && !strategy(rules_state, city->order.id, defence_strategy)) return;
	const int32_t hurrying = government(rules_state, city)->hurrying;
	if (hurrying == biq::Government::forced_labor &&
	    city->hurry_citizens(rules_state, 0) > city->population.size / 2)
		return;
	if (government(rules_state, city)->hurrying == biq::Government::paid) {
		Player* p = player(rules_state, city->owner);
		int32_t reserve = static_cast<int32_t>(static_cast<uint32_t>(civ3::player(rules_state, city->owner)->city_count) << 4);
		const int32_t wonders = p->count_wonders_with_small_flag(rules_state, biq::Building::treasury_interest, nullptr);
		if (wonders > 0) reserve = reserve + 1000 / wonders;
		if (p->gold_rest + p->gold_key <= reserve) return;
	}
	if (city->order_turns(rules_state, &city->order, true) > 2) city->hurry(rules_state, 8);
}

// Slot method_54: the wonder order of another city of its owner's with
// fewer shields toward it than this city has, that this city can build, of
// the greatest cost, taken over (that city then chooses anew through its
// slot method_54); a reducer of corruption only where this city is no
// nearer the capital than that one [likely: the forbidden palace's spread].
// Without a capital or such an order, the costliest it can build where it
// has eight turns' shields toward its order, else the AI's choice.
void civ3::City::take_wonder(civ3::GameState& rules_state) {
	City* city = this;
	int32_t id_storage{};
	int32_t type_storage{};
	int32_t* const type = &type_storage, *id = &id_storage;
	IdList* cities = &rules_state.city_list;
	Map* map = &rules_state.scenario.map;
	City* capital(static_cast<City*>(cities->object(civ3::player(rules_state, city->owner)->capital)));
	City* chosen(0);
	int32_t most = 0;
	if (capital && cities->last >= 0) {
		for (int32_t i = 0; i <= cities->last; ++i) {
			City* other(static_cast<City*>(cities->object(i)));
			if (!other || other->owner != city->owner) continue;
			if (other->shields_toward_order() >= city->shields_toward_order()) continue;
			other->get_order(type, id);
			if ((*type) != City::improvement) continue;
			const int32_t b = (*id);
			auto& bldg = rules_state.scenario.buildings[b];
			const uint32_t kinds = bldg.characteristics;
			if ((kinds & biq::Building::wonder) != biq::Building::wonder &&
			    (kinds & biq::Building::small_wonder) != biq::Building::small_wonder)
				continue;
			if (bldg.small_wonder_flags & biq::Building::reduces_corruption) {
				const auto absolute = [](int32_t v) { return v < 0 ? -v : v; };
				int32_t dx = absolute(static_cast<int32_t>(static_cast<uint32_t>(int32_t{other->x}) - static_cast<uint32_t>(int32_t{capital->x})));
				if ((map->wrap_flags & Map::wraps_x) && dx > map->width / 2) dx = static_cast<int32_t>(static_cast<uint32_t>(map->width) - static_cast<uint32_t>(dx));
				dx = absolute(dx);
				const int32_t dy = absolute(map->distance_y(int32_t{other->y}, int32_t{capital->y}));
				const int32_t longer = dx > dy ? dx : dy, shorter = dx > dy ? dy : dx;
				const int32_t to_city = map->distance(int32_t{city->x}, int32_t{city->y}, int32_t{capital->x}, int32_t{capital->y});
				const int32_t to_other = longer - ((dx + dy) / 2 - shorter + 1) / 2;
				if (to_city < to_other) continue;
			}
			if (!city->can_build_improvement(rules_state, b, 0u)) continue;
			if (bldg.cost > most) {
				most = bldg.cost;
				chosen = other;
			}
		}
	}
	if (chosen) {
		(*type) = chosen->order.type;
		(*id) = chosen->order.id;
		city->set_production(rules_state, chosen->order.type, chosen->order.id, 0u);
		chosen->take_wonder(rules_state);
		return;
	}
	const int32_t net = city->yields[City::shields_net];
	const int32_t turns_of = net < 1 ? 1 : net;
	if (city->shields_toward_order() >= turns_of * 8) {
		city->build_costliest(rules_state);
	} else {
		city->ai_set_production(rules_state, 0);
	}
}

// Slot method_6c (`unit`, or none for `type`'s): whether the AI counts it: a
// land unit that captures no one, can rescue none and can defend, of
// offence or defence (for a type, one of defence above 0); a ship or an
// aircraft with room left (for a type, of a capacity above 0).
uint32_t civ3::City::counts_unit(civ3::GameState& rules_state, Unit* u, int32_t type) {
	UnitType* t = civ3::scenario::unit_type(rules_state, u ? u->type : type);
	const int32_t cls = t->unit_class;
	if (cls == UnitType::sea || cls == UnitType::air) {
		if (!u) return t->capacity > 0;
		if (room(rules_state, u) < 0) return false;
		return static_cast<int32_t>(static_cast<uint32_t>(u->capacity(rules_state)) - static_cast<uint32_t>(u->carried_count(rules_state))) > 0;
	}
	if (cls != UnitType::land) return false;
	if (u) {
		if (u->captive_race != -1) return false;
		if (u->can_rescue_captive(rules_state)) return false;
		if (u->defence_strength(rules_state) <= 0) return false;
		return strategy(rules_state, u->type, offence_strategy) || strategy(rules_state, u->type, defence_strategy);
	}
	if (t->defence <= 0) return false;
	return strategy(rules_state, type, offence_strategy) || strategy(rules_state, type, defence_strategy);
}

// Slot method_68 (`flags`, `holds`, `ships`): in a capture-the-flag game, a
// city other than its owner's capital counts its flag units into `flags`;
// off the capital's landmass, whether its land units with captives
// outnumber the room on its ships and aircraft and on its owner's ships of
// room within 169 tiles of it (`ships`); whether it has flag units and no
// fewer than its land units the AI counts, the ships enough (`holds`).
// Whether either is so.
uint8_t civ3::City::flag_needs(civ3::GameState& rules_state, int32_t* flags, uint8_t* holds, uint8_t* ships) {
	City* city = this;
	int32_t around_value{};
	constexpr uint32_t depth = 0x2c, tiles_around = 0xa9;

	int32_t walk_storage{};
	const units::Stack walk{&walk_storage};
	int32_t around_storage{};
	const Around around{depth, &around_storage, &around_value};
	(*ships) = 0;
	(*holds) = 0;
	(*flags) = 0;
	if (!(rules_state.game.flags & flag_games)) return false;
	if (city->id == civ3::player(rules_state, city->owner)->capital) return false;
	Map* map = &rules_state.scenario.map;
	int32_t carried = 0, captors = 0, counted = 0;
	const int16_t land = civ3::map::tile_at(rules_state, city->x, city->y)->get_landmass();
	const bool away = player(rules_state, city->owner)->capital_landmass(rules_state) != land;
	IdList* units = &rules_state.unit_list;
	const auto counts = [&](Unit* u) {
		return city->counts_unit(rules_state, u, static_cast<int32_t>(none)) != 0;
	};
	if (map->in_bounds(int32_t{city->x}, int32_t{city->y})) {
		for (int32_t id = walk.first(rules_state, civ3::map::tile_at(rules_state, city->x, city->y)); id != -1; id = walk.after(rules_state)) {
			Unit* u = find_unit(units, id);
			if (!u) continue;
			const int32_t cls = civ3::scenario::unit_type(rules_state, u->type)->unit_class;
			if (u->has_ability(rules_state, UnitType::flag_unit)) {
				(*flags) = (*flags) + 1;
			} else if (cls == UnitType::sea || cls == UnitType::air) {
				if (away && counts(u)) ++carried;
			} else {
				if (u->captive_race != -1) ++captors;
				if (counts(u)) ++counted;
			}
		}
	}
	bool short_of_ships = false;
	if (away && captors > carried) {
		for (int32_t k = 0; k < static_cast<int32_t>(tiles_around) && carried < captors; ++k) {
			map::neighbor_offset(k, around.dx, around.dy);
			const int32_t x = map->wrap_x(city->x + (*around.dx));
			const int32_t y = civ3::map::wrap_coord(city->y + (*around.dy), map->height, map->wrap_flags & Map::wraps_y);
			if (!map->in_bounds(x, y)) continue;
			for (int32_t id = walk.first(rules_state, civ3::map::tile_at(rules_state, x, y)); id != -1; id = walk.after(rules_state)) {
				Unit* u = find_unit(units, id);
				if (!u || civ3::scenario::unit_type(rules_state, u->type)->unit_class == UnitType::land || u->owner != int32_t{city->owner}) continue;
				if (room(rules_state, u) < 0) continue;
				if (room(rules_state, u) > 0 && ++carried >= captors) break;
			}
		}
		short_of_ships = carried < captors;
	}
	(*ships) = short_of_ships ? 1 : 0;
	const int32_t held = (*flags);
	const bool holding = counted <= held && held > 0 && !(short_of_ships && carried < captors);
	(*holds) = holding ? 1 : 0;
	return short_of_ships || holding;
}

