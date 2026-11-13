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
#include "civ3/override.h"

CIV3_HAND_WRITTEN(best_specialist);
CIV3_HAND_WRITTEN(city_add_specialists);
CIV3_HAND_WRITTEN(player_find_enemy_near);

namespace {

using civ3::City;
using civ3::Field;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::UnitType;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(Player::Layout);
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
// The capture-the-flag games (Game::flags) and their flag units' ability;
// the AI strategies of offence and defence.
constexpr uint32_t flag_games = 0x24000;
constexpr int32_t flag_unit = 0xd, army = 0x12;
constexpr uint32_t offence_strategy = 1, defence_strategy = 2;
// The small wonder flag of larger armies (Building's builds_larger_armies).
constexpr uint32_t larger_armies = 1u << 2;
// The citizens' moods citizens_in_mood counts: content and unhappy [likely].
constexpr int32_t mood_happy = 0, mood_unhappy = 2;
// The most swaps of a worked tile for a better one.
constexpr int32_t most_swaps = 100;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
template <class T> Field<T> of(const Cpu& c, uint32_t global, int32_t player, uint32_t offset = 0) {
	return {c.mem, global + u32(player) * player_size + offset};
}
UnitType unit_type(const Cpu& c, int32_t t) { return civ3::Ptr<UnitType>(c.mem, civ3::globals::scenario_unit_types)[u32(t)]; }
civ3::biq::Government government(const Cpu& c, const City& city) {
	return civ3::Ptr<civ3::biq::Government>(c.mem, civ3::globals::scenario_governments)[u32(
		of<int32_t>(c, civ3::globals::players_government, city.owner()))];
}
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_at(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, tile_index(map, x, y));
}
// A coordinate wrapped where the map wraps that way, as the originals
// inline it.
int32_t wrapped(int32_t v, int32_t size, bool wraps) {
	if (!wraps) return v;
	return v < 0 ? plus(v, size) : v >= size ? static_cast<int32_t>(u32(v) - u32(size)) : v;
}
bool on_map(const Map& m, int32_t x, int32_t y) { return x >= 0 && x < m.width() && y >= 0 && y < m.height(); }
int32_t defenders_wanted(Cpu& c, uint32_t depth, const City& city) {
	return static_cast<int32_t>(civ3::virtual_at(c, depth, city.addr, City::defenders_wanted));
}
int32_t defenders_here(Cpu& c, uint32_t depth, const City& city) {
	return civ3::direct_at<civ3::map::count_units_at>(c, depth, int32_t{city.x()}, int32_t{city.y()}, defenders_filter, 1, -1, -1);
}
bool strategy(const Cpu& c, int32_t type, uint32_t s) { return (unit_type(c, type).ai_strategies() & s) != 0; }

// The `k`th tile around the city (neighbor_offset into the frame's dx and
// dy), wrapped inline.
struct Around {
	Cpu& c;
	uint32_t depth;
	civ3::gaddr<int32_t> dx, dy;
	void at(const City& city, int32_t k, int32_t& x, int32_t& y) const {
		const Map map = civ3::the_map(c);
		civ3::direct_at<civ3::map::neighbor_offset>(c, depth, k, dx, dy);
		x = wrapped(plus(city.x(), Field<int32_t>(c.mem, dx.addr)), map.width(), map.wrap_flags() & Map::wraps_x);
		y = wrapped(plus(city.y(), Field<int32_t>(c.mem, dy.addr)), map.height(), map.wrap_flags() & Map::wraps_y);
	}
	// The same with the map's wrap_x and wrap_y called.
	void at_called(const City& city, int32_t k, int32_t& x, int32_t& y) const {
		const Map map = civ3::the_map(c);
		civ3::direct_at<civ3::map::neighbor_offset>(c, depth, k, dx, dy);
		x = civ3::direct_at<civ3::map::wrap_x>(c, depth, map, plus(city.x(), Field<int32_t>(c.mem, dx.addr)));
		y = civ3::direct_at<civ3::map::wrap_y>(c, depth, map, plus(city.y(), Field<int32_t>(c.mem, dy.addr)));
	}
};

// The room a ship or aircraft has left: its type's capacity, one more for an
// army of a player with a larger armies' small wonder, less what it carries.
int32_t room(Cpu& c, uint32_t depth, const Unit& u) {
	int32_t capacity = unit_type(c, u.type()).capacity();
	if (civ3::direct_at<civ3::units::has_ability>(c, depth, u, army) &&
	    civ3::direct_at<civ3::players::count_wonders_with_small_flag>(c, depth, civ3::player(c, u32(u.owner())), larger_armies,
	                                                                  City(c, 0)) > 0)
		capacity = plus(capacity, 1);
	return static_cast<int32_t>(u32(capacity) - u32(civ3::direct_at<civ3::units::carried_count>(c, depth, u)));
}

} // namespace

namespace civ3::cities {

// The value of a tile (x, y) the city could work, the city short of
// `food_needed` food: its food weighed the most where growth needs no
// improvement (a quarter as much otherwise, more with the governor's food
// emphasis), its shields toward an order that still costs more and its
// commerce by the governor's emphases (none under a catastrophic
// corruption's government); a starving city weighs the food that covers its
// shortfall above all.
int32_t ai_tile_value(rc::Cpu& c, City city, int32_t x, int32_t y, int32_t food_needed) {
	constexpr uint32_t depth = 0x14;
	int32_t left = static_cast<int32_t>(u32(city.yields()[City::food_surplus]) - u32(food_needed));
	if (direct_at<requires_improvement_to_grow>(c, depth, city) == -1) left = static_cast<int32_t>(u32(left) - 2);
	const bool starving = left < 0;
	int32_t value = 0;
	if (government(c, city).corruption() != catastrophic) {
		if (direct_at<order_cost>(c, depth, city) > city.shields()) {
			const int32_t w = starving ? 4 : (city.governor() & emphasises_shields) ? 0x40 : 0x10;
			value = times(direct_at<tile_yield_at>(c, depth, city, shields, x, y), w);
		}
		const int32_t w = starving ? 1 : (city.governor() & emphasises_commerce) ? 4 : 1;
		value = plus(value, times(direct_at<tile_yield_at>(c, depth, city, commerce, x, y), w));
	}
	const int32_t food_here = direct_at<tile_yield_at>(c, depth, city, food, x, y);
	if (starving) {
		const int32_t over = plus(left, food_here);
		const int32_t covering = static_cast<int32_t>(u32(food_here) - u32(over < 0 ? 0 : over));
		const int32_t emphasis = (city.governor() & emphasises_food) == emphasises_food ? 4 : 1;
		const int32_t growth = direct_at<requires_improvement_to_grow>(c, depth, city) == -1 ? 4 : 0;
		return plus(times(times(growth, static_cast<int32_t>(u32(food_here) - u32(covering))), emphasis),
		            plus(times(covering, 16), value));
	}
	const int32_t emphasis = (city.governor() & emphasises_food) == emphasises_food ? 4 : 1;
	const int32_t growth = direct_at<requires_improvement_to_grow>(c, depth, city) == -1 ? 4 : 0;
	return plus(value, times(times(growth, emphasis), food_here));
}

// Slot ai_keeps: whether a defender of `type` stays in it: where it has no
// more defenders than it wants, or nothing better to build, yes; for a type
// of less defence than its best, no; else whether its defensive units on its
// tile not escorting and as strong as the best are no more than it wants.
bool ai_keeps(rc::Cpu& c, City city, int32_t type) {
	constexpr uint32_t depth = 0x18;
	const units::Stack walk{c, c.esp - 8};
	if (defenders_here(c, depth, city) <= defenders_wanted(c, depth, city)) return true;
	const int32_t best = static_cast<int32_t>(virtual_at(c, depth, city.addr, City::best_defender, {0, 0}));
	if (best == -1) return true;
	if (unit_type(c, type).defence() < unit_type(c, best).defence()) return false;
	int32_t strong = 0;
	const Map map = the_map(c);
	if (on_map(map, city.x(), city.y())) {
		const IdList units = the_unit_list(c);
		for (int32_t id = walk.first(tile_at(c, depth, city.x(), city.y()), depth); id != -1; id = walk.after()) {
			const Unit u{c.mem, units.object(id)};
			if (!u || !strategy(c, u.type(), defence_strategy)) continue;
			if (direct_at<units::escortee>(c, depth, u) != -1) continue;
			if (direct_at<units::defence_strength>(c, depth, u) >= unit_type(c, best).defence()) ++strong;
		}
	}
	return strong <= defenders_wanted(c, depth, city);
}

// Slot method_2c: whether its defenders reach what it wants (with an enemy
// near, at least 2), else one fewer (at least 2).
bool ai_enough_defenders(rc::Cpu& c, City city) {
	constexpr uint32_t depth = 0xc;
	const uint32_t owner = player(c, city.owner()).addr;
	const bool enemy = static_cast<uint8_t>(method_at(c, depth, civ3_player_find_enemy_near, owner,
	                                                  {u32(int32_t{city.x()}), u32(int32_t{city.y()}), 1, 1, 0, 0, 0, 0x31, 0})) != 0;
	int32_t need;
	if (enemy) {
		need = defenders_wanted(c, depth, city) < 2 ? 2 : defenders_wanted(c, depth, city);
	} else {
		need = defenders_wanted(c, depth, city) - 1 < 2 ? 2 : defenders_wanted(c, depth, city) - 1;
	}
	return defenders_here(c, depth, city) >= need;
}

// Slot method_30: whether a tile of its area that it controls has pollution
// or craters (none for player 0, the slot's argument).
bool ai_has_polluted_tile(rc::Cpu& c, City city) {
	constexpr uint32_t depth = 0x1c;
	const Around around{c, depth, gaddr<int32_t>(c.esp - 8), gaddr<int32_t>(c.esp - 4)};
	const Map map = the_map(c);
	for (int32_t k = 1; k < area_tiles; ++k) {
		int32_t x, y;
		around.at(city, k, x, y);
		if (!on_map(map, x, y)) continue;
		if (!direct_at<controls_tile>(c, depth, city, k, true)) continue;
		if (static_cast<uint8_t>(virtual_at(c, depth, tile_at(c, depth, x, y).addr, Tile::has_pollution_or_craters, {0}))) return true;
	}
	return false;
}

// Slot worst_worked_tile: of the tiles in its area, the one of the least
// value for its own food (ai_tile_value), or 0.
int32_t worst_worked_tile(rc::Cpu& c, City city) {
	constexpr uint32_t depth = 0x20;
	const Around around{c, depth, gaddr<int32_t>(c.esp - 8), gaddr<int32_t>(c.esp - 4)};
	const Map map = the_map(c);
	int32_t least = 9999, chosen = 0;
	for (int32_t k = 1; k < area_tiles; ++k) {
		int32_t x, y;
		around.at(city, k, x, y);
		if (!on_map(map, x, y)) continue;
		if (tile_at(c, depth, x, y).city_area() != city.id()) continue;
		const int32_t v = direct_at<ai_tile_value>(c, depth, city, x, y, direct_at<tile_yield_at>(c, depth, city, food, x, y));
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
// unhappy citizens than content, and swaps its worst worked tile for a
// better free one, up to 100 times. Idle citizens left are made specialists
// of the most luxury, science and tax that its owner's techs allow, science
// or tax first by what its research wants, or of none.
void assign_citizens(rc::Cpu& c, City city, uint32_t keep) {
	constexpr uint32_t depth = 0x30;
	const uint32_t entry = c.esp;
	const Around called{c, depth, gaddr<int32_t>(entry - 4), gaddr<int32_t>(entry - 8)};
	const Around inlined{c, depth, gaddr<int32_t>(entry - 0x14), gaddr<int32_t>(entry - 0x10)};
	const int32_t own = city.owner();
	const Map map = the_map(c);
	const Player p = player(c, u32(own));
	const bool human = (the_game(c).human_players() & (1u << (u32(of<int32_t>(c, globals::players_id, own)) & 31))) != 0;
	const bool managed = !human || static_cast<uint8_t>(keep) || (city.governor() & manages_citizens) == manages_citizens;
	// Whether its specialists should bring science before tax.
	bool science = false;
	const int32_t research = of<int32_t>(c, globals::players_research, own);
	if (research != Field<int32_t>(c.mem, globals::scenario_tech_count) && p.tax_rate() > p.science_rate()) {
		const int32_t least = Field<int32_t>(c.mem, globals::scenario_min_research_turns);
		science = direct_at<players::research_turns>(c, depth, p, research, false) > least;
	}
	if (human) {
		if (science) {
			if (of<int32_t>(c, globals::players_science_rate, own) == 0) science = false;
		} else if (of<int32_t>(c, globals::players_science_rate, own, 4) == 0) {
			science = true;
		}
	}
	if (managed) direct_at<reset_specialists>(c, depth, city, city.population().specialists(), -1);
	for (int32_t k = 1; k < area_tiles; ++k) {
		if (!managed && direct_at<controls_tile>(c, depth, city, k, true)) continue;
		int32_t x, y;
		called.at_called(city, k, x, y);
		if (!direct_at<map::in_bounds>(c, depth, map, x, y)) continue;
		if (tile_at(c, depth, x, y).city_area() == city.id()) direct_at<stop_working_tile>(c, depth, city, k);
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
			if (!on_map(map, x, y) || tile_at(c, depth, x, y).city_area() != -1) continue;
			if (!direct_at<controls_tile>(c, depth, city, k, true)) continue;
			const int32_t v = direct_at<ai_tile_value>(c, depth, city, x, y, 0);
			if (v > most) {
				most = v;
				chosen = k;
			}
		}
		return chosen;
	};
	while (direct_at<idle_workers>(c, depth, city) > 0) {
		const int32_t k = best_free(inlined, true);
		if (k == 0) break;
		direct_at<start_working_tile>(c, depth, city, k);
	}
	if (managed) {
		const auto entertainer = static_cast<uint32_t>(method_at(c, depth, civ3_best_specialist, city.addr, {0}));
		const auto moods = [&](int32_t m) { return direct_at<citizens_in_mood>(c, depth, city, m); };
		for (;;) {
			const int32_t unhappy = moods(mood_unhappy);
			if (moods(mood_happy) >= unhappy) break;
			if (!method_at(c, depth, civ3_city_add_specialists, city.addr, {1, 0, entertainer})) break;
		}
		for (int32_t swaps = 0;;) {
			++swaps;
			const auto worst = static_cast<int32_t>(virtual_at(c, depth, city.addr, City::worst_worked_tile));
			if (worst == 0) break;
			const int32_t better = best_free(inlined, false);
			if (better == 0) break;
			int32_t bx, by, wx, wy;
			inlined.at(city, better, bx, by);
			inlined.at(city, worst, wx, wy);
			const int32_t gain = direct_at<ai_tile_value>(c, depth, city, bx, by, direct_at<tile_yield_at>(c, depth, city, food, wx, wy));
			const int32_t kept = direct_at<ai_tile_value>(c, depth, city, wx, wy, direct_at<tile_yield_at>(c, depth, city, food, wx, wy));
			if (gain <= kept) break;
			direct_at<stop_working_tile>(c, depth, city, worst);
			direct_at<start_working_tile>(c, depth, city, better);
			if (swaps >= most_swaps) break;
		}
	}
	while (direct_at<idle_workers>(c, depth, city) > 0) {
		int32_t most = 0, chosen = -1;
		for (int32_t k = 0; k < the_scenario(c).citizen_count(); ++k) {
			const auto z = Ptr<biq::Citizen>(c.mem, globals::scenario_citizens)[u32(k)];
			if (!direct_at<players::has_tech>(c, depth, p, z.required_tech())) continue;
			const int32_t first = science ? z.research() : z.tax(), second = science ? z.tax() : z.research();
			const int32_t v = plus(z.luxury(), times(plus(second, times(first, 2)), 2));
			if (v > most) {
				most = v;
				chosen = k;
			}
		}
		if (chosen < 0) {
			method_at(c, depth, civ3_city_add_specialists, city.addr, {u32(direct_at<idle_workers>(c, depth, city)), 1, none});
			return;
		}
		method_at(c, depth, civ3_city_add_specialists, city.addr, {1, 1, u32(chosen)});
	}
}

// Slot method_44 (`exact`): the tiles of its area on its landmass and in its
// owner's territory where its slot instruct_worker finds no job.
int32_t ai_tiles_without_jobs(rc::Cpu& c, City city, uint32_t exact) {
	constexpr uint32_t depth = 0x28;
	const Around around{c, depth, gaddr<int32_t>(c.esp - 0xc), gaddr<int32_t>(c.esp - 8)};
	const Map map = the_map(c);
	const int16_t land = tile_at(c, depth, city.x(), city.y()).landmass_of(c);
	int32_t count = 0;
	for (int32_t k = 1; k < area_tiles; ++k) {
		int32_t x, y;
		around.at(city, k, x, y);
		if (!on_map(map, x, y)) continue;
		if (tile_at(c, depth, x, y).landmass_of(c) != land) continue;
		const auto territory = static_cast<uint8_t>(virtual_at(c, depth, tile_at(c, depth, x, y).addr, Tile::get_territory));
		if (territory != city.owner()) continue;
		if (!virtual_at(c, depth, city.addr, City::instruct_worker, {u32(x), u32(y), exact, 0})) ++count;
	}
	return count;
}

// Slot supported_units: its owner's units of its id's ai_city.
int32_t supported_units(rc::Cpu& c, City city) {
	const IdList units = the_unit_list(c);
	int32_t n = 0;
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit u{c.mem, units.object(i)};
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
void ai_rush_unit(rc::Cpu& c, City city) {
	constexpr uint32_t depth = 0x10;
	const gaddr<int32_t> id(c.esp - 8), type(c.esp - 4);
	direct_at<get_order>(c, depth, city, type, id);
	if (Field<int32_t>(c.mem, type.addr) != City::improvement || [&] {
		    const auto b = Ptr<biq::Building>(c.mem, globals::scenario_buildings)[u32(Field<int32_t>(c.mem, id.addr))];
		    const uint32_t kinds = b.characteristics();
		    return (kinds & biq::Building::wonder) != biq::Building::wonder &&
		           (kinds & biq::Building::small_wonder) != biq::Building::small_wonder && b.spaceship_part() == -1;
	    }())
		virtual_at(c, depth, city.addr, City::ai_set_production, {0});
	if (direct_at<shields_toward_order>(c, depth, city) <= 0) return;
	Field<int32_t>(c.mem, type.addr) = city.order().type();
	Field<int32_t>(c.mem, id.addr) = city.order().id();
	if (city.order().type() != City::unit) return;
	if (!strategy(c, city.order().id(), offence_strategy) && !strategy(c, city.order().id(), defence_strategy)) return;
	const int32_t hurrying = government(c, city).hurrying();
	if (hurrying == biq::Government::forced_labor &&
	    direct_at<hurry_citizens>(c, depth, city, 0) > city.population().size() / 2)
		return;
	if (government(c, city).hurrying() == biq::Government::paid) {
		const Player p = player(c, city.owner());
		int32_t reserve = static_cast<int32_t>(u32(of<int32_t>(c, globals::players_city_count, city.owner())) << 4);
		const int32_t wonders = direct_at<players::count_wonders_with_small_flag>(c, depth + 4, p, biq::Building::treasury_interest, City(c, 0));
		if (wonders > 0) reserve = plus(reserve, 1000 / wonders);
		if (plus(p.gold_rest(), p.gold_key()) <= reserve) return;
	}
	if (direct_at<order_turns>(c, depth, city, gaddr<CityOrder>(id.addr), true) > 2) direct_at<hurry>(c, depth, city, 8);
}

// Slot method_54: the wonder order of another city of its owner's with
// fewer shields toward it than this city has, that this city can build, of
// the greatest cost, taken over (that city then chooses anew through its
// slot method_54); a reducer of corruption only where this city is no
// nearer the capital than that one [likely: the forbidden palace's spread].
// Without a capital or such an order, the costliest it can build where it
// has eight turns' shields toward its order, else the AI's choice.
void ai_take_wonder(rc::Cpu& c, City city) {
	constexpr uint32_t depth = 0x40;
	const gaddr<int32_t> type(c.esp - 4), id(c.esp - 8);
	const IdList cities = the_city_list(c);
	const Map map = the_map(c);
	const City capital(c, cities.object(of<int32_t>(c, globals::players_capital, city.owner())));
	City chosen(c, 0);
	int32_t most = 0;
	if (capital && cities.last() >= 0) {
		for (int32_t i = 0; i <= cities.last(); ++i) {
			const City other(c, cities.object(i));
			if (!other || other.owner() != city.owner()) continue;
			if (direct_at<shields_toward_order>(c, depth, other) >= direct_at<shields_toward_order>(c, depth, city)) continue;
			direct_at<get_order>(c, depth, other, type, id);
			if (Field<int32_t>(c.mem, type.addr) != City::improvement) continue;
			const int32_t b = Field<int32_t>(c.mem, id.addr);
			const auto bldg = Ptr<biq::Building>(c.mem, globals::scenario_buildings)[u32(b)];
			const uint32_t kinds = bldg.characteristics();
			if ((kinds & biq::Building::wonder) != biq::Building::wonder &&
			    (kinds & biq::Building::small_wonder) != biq::Building::small_wonder)
				continue;
			if (bldg.small_wonder_flags() & biq::Building::reduces_corruption) {
				const auto absolute = [](int32_t v) { return v < 0 ? -v : v; };
				int32_t dx = absolute(static_cast<int32_t>(u32(int32_t{other.x()}) - u32(int32_t{capital.x()})));
				if ((map.wrap_flags() & Map::wraps_x) && dx > map.width() / 2) dx = static_cast<int32_t>(u32(map.width()) - u32(dx));
				dx = absolute(dx);
				const int32_t dy = absolute(direct_at<map::distance_y>(c, depth, map, int32_t{other.y()}, int32_t{capital.y()}));
				const int32_t longer = dx > dy ? dx : dy, shorter = dx > dy ? dy : dx;
				const int32_t to_city = direct_at<map::distance>(c, depth, map, int32_t{city.x()}, int32_t{city.y()},
				                                                 int32_t{capital.x()}, int32_t{capital.y()});
				const int32_t to_other = longer - ((dx + dy) / 2 - shorter + 1) / 2;
				if (to_city < to_other) continue;
			}
			if (!direct_at<can_build_improvement>(c, depth, city, b, 0u)) continue;
			if (bldg.cost() > most) {
				most = bldg.cost();
				chosen = other;
			}
		}
	}
	if (chosen) {
		Field<int32_t>(c.mem, type.addr) = chosen.order().type();
		Field<int32_t>(c.mem, id.addr) = chosen.order().id();
		direct_at<set_production>(c, depth, city, chosen.order().type().get(), chosen.order().id().get(), 0u);
		virtual_at(c, depth, chosen.addr, City::take_wonder);
		return;
	}
	const int32_t net = city.yields()[City::shields_net];
	const int32_t turns_of = net < 1 ? 1 : net;
	if (direct_at<shields_toward_order>(c, depth, city) >= times(turns_of, 8)) {
		virtual_at(c, depth, city.addr, City::build_costliest);
	} else {
		virtual_at(c, depth, city.addr, City::ai_set_production, {0});
	}
}

// Slot method_6c (`unit`, or none for `type`'s): whether the AI counts it: a
// land unit that captures no one, can rescue none and can defend, of
// offence or defence (for a type, one of defence above 0); a ship or an
// aircraft with room left (for a type, of a capacity above 0).
bool ai_counts_unit(rc::Cpu& c, City, gaddr<void> unit, int32_t type) {
	constexpr uint32_t depth = 8;
	const Unit u(c.mem, unit.addr);
	const UnitType t = unit_type(c, u ? u.type().get() : type);
	const int32_t cls = t.unit_class();
	if (cls == UnitType::sea || cls == UnitType::air) {
		if (!u) return t.capacity() > 0;
		if (room(c, depth, u) < 0) return false;
		return static_cast<int32_t>(u32(direct_at<units::capacity>(c, depth, u)) - u32(direct_at<units::carried_count>(c, depth, u))) > 0;
	}
	if (cls != UnitType::land) return false;
	if (u) {
		if (u.captive_race() != -1) return false;
		if (direct_at<units::can_rescue_captive>(c, depth, u)) return false;
		if (direct_at<units::defence_strength>(c, depth, u) <= 0) return false;
		return strategy(c, u.type(), offence_strategy) || strategy(c, u.type(), defence_strategy);
	}
	if (t.defence() <= 0) return false;
	return strategy(c, type, offence_strategy) || strategy(c, type, defence_strategy);
}

// Slot method_68 (`flags`, `holds`, `ships`): in a capture-the-flag game, a
// city other than its owner's capital counts its flag units into `flags`;
// off the capital's landmass, whether its land units with captives
// outnumber the room on its ships and aircraft and on its owner's ships of
// room within 169 tiles of it (`ships`); whether it has flag units and no
// fewer than its land units the AI counts, the ships enough (`holds`).
// Whether either is so.
bool ai_flags(rc::Cpu& c, City city, gaddr<int32_t> flags, gaddr<uint8_t> holds, gaddr<uint8_t> ships) {
	constexpr uint32_t depth = 0x2c, tiles_around = 0xa9;
	const uint32_t entry = c.esp;
	const units::Stack walk{c, entry - 0x18};
	const Around around{c, depth, gaddr<int32_t>(entry - 8), gaddr<int32_t>(entry - 4)};
	rc::wr8(c.mem, ships.addr, 0);
	rc::wr8(c.mem, holds.addr, 0);
	Field<int32_t>(c.mem, flags.addr) = 0;
	if (!(the_game(c).flags() & flag_games)) return false;
	if (city.id() == of<int32_t>(c, globals::players_capital, city.owner())) return false;
	const Map map = the_map(c);
	int32_t carried = 0, captors = 0, counted = 0;
	const int16_t land = tile_at(c, depth, city.x(), city.y()).landmass_of(c);
	const bool away = direct_at<players::capital_landmass>(c, depth, player(c, city.owner())) != land;
	const IdList units = the_unit_list(c);
	const auto counts = [&](const Unit& u) {
		return virtual_at(c, depth, city.addr, City::counts_unit, {u.addr, none}) != 0;
	};
	if (direct_at<map::in_bounds>(c, depth, map, int32_t{city.x()}, int32_t{city.y()})) {
		for (int32_t id = walk.first(tile_at(c, depth, city.x(), city.y()), depth); id != -1; id = walk.after()) {
			const Unit u{c.mem, units.object(id)};
			if (!u) continue;
			const int32_t cls = unit_type(c, u.type()).unit_class();
			if (direct_at<units::has_ability>(c, depth, u, flag_unit)) {
				Field<int32_t>(c.mem, flags.addr) = plus(Field<int32_t>(c.mem, flags.addr), 1);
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
			direct_at<map::neighbor_offset>(c, depth, k, around.dx, around.dy);
			const int32_t x = direct_at<map::wrap_x>(c, depth, map, plus(city.x(), Field<int32_t>(c.mem, around.dx.addr)));
			const int32_t y = wrapped(plus(city.y(), Field<int32_t>(c.mem, around.dy.addr)), map.height(), map.wrap_flags() & Map::wraps_y);
			if (!direct_at<map::in_bounds>(c, depth, map, x, y)) continue;
			for (int32_t id = walk.first(tile_at(c, depth, x, y), depth); id != -1; id = walk.after()) {
				const Unit u{c.mem, units.object(id)};
				if (!u || unit_type(c, u.type()).unit_class() == UnitType::land || u.owner() != int32_t{city.owner()}) continue;
				if (room(c, depth, u) < 0) continue;
				if (room(c, depth, u) > 0 && ++carried >= captors) break;
			}
		}
		short_of_ships = carried < captors;
	}
	rc::wr8(c.mem, ships.addr, short_of_ships ? 1 : 0);
	const int32_t held = Field<int32_t>(c.mem, flags.addr);
	const bool holding = counted <= held && held > 0 && !(short_of_ships && carried < captors);
	rc::wr8(c.mem, holds.addr, holding ? 1 : 0);
	return short_of_ships || holding;
}

} // namespace civ3::cities

CIV3_ADAPTER(city_ai_tile_value, civ3::cities::ai_tile_value);
CIV3_ADAPTER(city_ai_keeps, civ3::cities::ai_keeps);
CIV3_ADAPTER(city_ai_enough_defenders, civ3::cities::ai_enough_defenders);
CIV3_ADAPTER(city_ai_has_polluted_tile, civ3::cities::ai_has_polluted_tile);
CIV3_ADAPTER(city_worst_worked_tile, civ3::cities::worst_worked_tile);
CIV3_ADAPTER(city_assign_citizens, civ3::cities::assign_citizens);
CIV3_ADAPTER(city_ai_tiles_without_jobs, civ3::cities::ai_tiles_without_jobs);
CIV3_ADAPTER(city_supported_units, civ3::cities::supported_units);
CIV3_ADAPTER(city_ai_rush_unit, civ3::cities::ai_rush_unit);
CIV3_ADAPTER(city_ai_take_wonder, civ3::cities::ai_take_wonder);
CIV3_ADAPTER(city_ai_counts_unit, civ3::cities::ai_counts_unit);
CIV3_ADAPTER(city_ai_flags, civ3::cities::ai_flags);
