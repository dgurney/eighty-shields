// What a player's turn asks of it (civ3/include/civ3/game/player.h): whether
// a tech can be reached, its research and capital set, which units count as
// its enemies', its cities' slot 0x4c, and the AI's picks of its best land
// unit, of a tech to take from another, of the city an uprising's message
// names and of a rival's city to sabotage or turn by propaganda.

#include "civ3/game/scenario.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/sight.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/globals.h"
#include "civ3/exe_names.h"
#include "civ3/game/state.h"

#include <cstdint>

namespace {

using civ3::City;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::UnitType;
constexpr uint32_t none = 0xFFFFFFFFu;
// A city's order of an improvement; the improvement flag that makes
// propaganda harder [guess: a courthouse-like flag].
constexpr int32_t order_improvement = 1;
constexpr uint32_t propaganda_flag = 0x80;
// The distance below which an uprising's camp is near a city; none found.
constexpr int32_t camp_near = 10, far = 9999;

bool knows(civ3::GameState& rules_state, Player* p, int32_t t) {
	return (static_cast<uint32_t>(rules_state.game.per_tech_1[t]) & civ3::bit(p->id)) != 0;
}

// The tile at (x, y), by the index the original inlines.

// A signed division as the original's idiv, which traps on a zero divisor
// and on the one overflow.

} // namespace

// A tech is reachable where it is none, known, or of an era with each of its
// prerequisites reachable.
bool civ3::Player::tech_reachable(civ3::GameState& rules_state, int32_t t) {
	Player* p = this;
	if (t == -1) return true;
	if (t != rules_state.scenario.tech_count && knows(rules_state, p, t)) return true;
	if (civ3::scenario::tech(rules_state, t)->era == -1) return false;
	for (uint32_t i = 0; i < 4; ++i)
		if (!p->tech_reachable(rules_state, civ3::scenario::tech(rules_state, t)->prerequisites[i])) return false;
	return true;
}

// A new research starts with no bulbs and no turns; the original leaves eax
// the tech where it was the research already, else 0.
int32_t civ3::Player::set_research(int32_t t) {
	Player* p = this;
	if (t == p->research) return t;
	p->research = t;
	p->research_bulbs = 0;
	p->research_turns = 0;
	return 0;
}

// Its at_war byte toward the unit's owner, or toward the barbarians for a
// unit of hidden nationality where it is a civilization other than the
// owner.
uint8_t civ3::Player::is_enemy_unit(civ3::GameState& rules_state, Unit* u) {
	Player* p = this;
	const int32_t id = p->id;
	if (u->has_ability(rules_state, UnitType::hidden_nationality) && id != -1 && id != 0 && id != u->owner)
		return p->at_war[0];
	return p->at_war[u->owner];
}

// The capital set, or none; with one, the trade network's resources
// recomputed and the players in the game with an embassy or a spy with it
// shown its tile.
void civ3::Player::set_capital(civ3::GameState& rules_state, City* city) {
	Player* p = this;
	if (!city) {
		p->capital = -1;
		return;
	}
	p->capital = city->id;
	rules_state.trade_net.recompute_resources(rules_state, false);
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (q == p->id) continue;
		Player* other = player(rules_state, q);
		if (!civ3::game::player_in_game(rules_state, other->id)) continue;
		if (p->embassy[q] || p->spy[q]) other->reveal_tile(rules_state, city->x, city->y);
	}
}

// Each of its cities' rush_unit (their slot 0x4c), the list read anew after
// each.
void civ3::Player::cities_rush_unit(civ3::GameState& rules_state) {
	Player* p = this;
	for (int32_t i = 0; i <= rules_state.city_list.last; ++i)
		if (City* city = find_city(&rules_state.city_list, i); city && int32_t{city->owner} == p->id)
			city->rush_unit(rules_state);
}

// The land unit type it can build and has a unit of with the best of three
// times the attack, twice the defence and the bombard, with twice the moves
// added where that is above none, if that is above none; -1 for none.
int32_t civ3::Player::best_unit(civ3::GameState& rules_state) {
	Player* p = this;
	int32_t best = 0, best_type = -1;
	for (int32_t t = 0; t < rules_state.scenario.unit_type_count; ++t) {
		if (civ3::scenario::unit_type(rules_state, t)->unit_class != UnitType::land) continue;
		if (!p->can_build_unit(rules_state, t, 0, false)) continue;
		IdList* units = &rules_state.unit_list;
		const int32_t last = units->last;
		for (int32_t i = 0; i <= last; ++i) {
			Unit* u = find_unit(units, i);
			if (!u || u->type != t || u->owner != p->id) continue;
			UnitType* r = civ3::scenario::unit_type(rules_state, t);
			int32_t score = static_cast<int32_t>(static_cast<uint32_t>(r->attack) * 3 + static_cast<uint32_t>(r->defence) * 2 + static_cast<uint32_t>(r->bombard_strength));
			if (score > 0) score = static_cast<int32_t>(static_cast<uint32_t>(score) + static_cast<uint32_t>(r->movement) * 2);
			if (score > best) {
				best = score;
				best_type = t;
			}
			break;
		}
	}
	return best_type;
}

// Its units of a type with the AI strategy on the landmass.
int32_t civ3::Player::strategy_units_on(civ3::GameState& rules_state, int32_t strategy, int32_t landmass) {
	Player* p = this;
	int32_t count = 0;
	for (int32_t i = 0; i <= rules_state.unit_list.last; ++i) {
		Unit* u = find_unit(&rules_state.unit_list, i);
		if (!u || u->owner != p->id) continue;
		if (!(civ3::scenario::unit_type(rules_state, u->type)->ai_strategies & civ3::bit(strategy))) continue;
		if (civ3::map::tile_at(rules_state, u->x, u->y)->get_landmass() == landmass) ++count;
	}
	return count;
}

// The tech other knows that it can research and values most (slot 0x54, as
// its own research's), above none; -1 for none.
int32_t civ3::Player::best_tech_from(civ3::GameState& rules_state, int32_t other) {
	Player* p = this;
	int32_t best = 0, best_tech = -1;
	for (int32_t t = 0; t < rules_state.scenario.tech_count; ++t) {
		if (!p->can_research(rules_state, t)) continue;
		if (!player(rules_state, other)->has_tech(rules_state, t)) continue;
		const int32_t v = static_cast<int32_t>(p->tech_value(rules_state, t, false, false));
		if (v > best) {
			best = v;
			best_tech = t;
		}
	}
	return best_tech;
}

// The city near a barbarian camp of the landmass (any for -1) that an
// uprising's message names: of the cities find_nearest_city finds for it
// on the camp's landmass, the nearest within 10. Its tribe into `tribe`,
// where given, -1 for none.
City* civ3::Player::city_for_message(civ3::GameState& rules_state, int32_t landmass, int32_t* tribe) {
	Player* p = this;
	if (tribe) (*tribe) = -1;
	int32_t best = far;
	City* found = nullptr;
	Map* map = &rules_state.scenario.map;
	for (uint32_t i = 0; i < (static_cast<uint32_t>(map->tile_count) & 0xFFFF); ++i) {
		const int32_t half = map->width >> 1;
		const int32_t y = civ3::checked_div(static_cast<int32_t>(i), half, "Player::city_for_message");
		const int32_t x = static_cast<int32_t>(static_cast<uint32_t>(y & 1) + static_cast<uint32_t>(static_cast<int32_t>(i) % half) * 2);
		if (landmass != -1 && civ3::map::tile_at(rules_state, x, y)->get_landmass() != landmass) continue;
		if (!civ3::map::tile_at(rules_state, x, y)->has_camp(0u)) continue;
		const int32_t on = civ3::map::tile_at(rules_state, x, y)->get_landmass();
		City* city = map::nearest_city(rules_state, static_cast<int32_t>(static_cast<uint32_t>(x) & 0xFFFF), static_cast<int32_t>(static_cast<uint32_t>(y) & 0xFFFF), p->id, on, none, none, nullptr);
		if (!city || rules_state.nearest_city_distance >= camp_near || rules_state.nearest_city_distance >= best) continue;
		if (tribe)
			(*tribe) =
			    static_cast<int16_t>(civ3::map::tile_at(rules_state, x, y)->get_barbarian_tribe());
		best = rules_state.nearest_city_distance;
		found = city;
	}
	return found;
}

// The target's city with the most stored shields toward its order, 16 times
// for a spaceship part and 4 times for a wonder; -1 for none above none.
int32_t civ3::Player::ai_sabotage_target(civ3::GameState& rules_state, int32_t target) {
	int32_t best = 0;
	City* found = nullptr;
	for (int32_t i = 0; i <= rules_state.city_list.last; ++i) {
		City* city = find_city(&rules_state.city_list, i);
		if (!city || int32_t{city->owner} != target) continue;
		int32_t v = city->shields;
		if (city->order.type == order_improvement) {
			biq::Building* b = &rules_state.scenario.buildings[city->order.id];
			if (b->spaceship_part != -1) v = static_cast<int32_t>(static_cast<uint32_t>(v) << 4);
			if (b->characteristics & biq::Building::wonder) v = static_cast<int32_t>(static_cast<uint32_t>(v) << 2);
		}
		if (v > best) {
			best = v;
			found = city;
		}
	}
	return found ? found->id : -1;
}

// The target's city most open to its propaganda: its citizens and those of
// its race, by a thousand over the distance to its nearest city; more where
// no unit is there and less the more units are; less for a capital, a city
// with an improvement of flag 0x80 and one celebrating, more for one in
// civil disorder. -1 for none above none.
int32_t civ3::Player::ai_propaganda_target(civ3::GameState& rules_state, int32_t target) {
	Player* p = this;
	int32_t best = 0;
	City* found = nullptr;
	for (int32_t i = 0; i <= rules_state.city_list.last; ++i) {
		City* city = find_city(&rules_state.city_list, i);
		if (!city || int32_t{city->owner} != target) continue;
		const int32_t ours = city->count_citizens_of_race(p->race);
		int32_t v = static_cast<int32_t>(static_cast<uint32_t>(city->population.size) + static_cast<uint32_t>(ours));
		civ3::map::nearest_city(rules_state, int32_t{city->x}, int32_t{city->y}, p->id, static_cast<int32_t>(none), static_cast<int32_t>(none), static_cast<int32_t>(none), nullptr);
		v = civ3::checked_div(v * 1000, rules_state.nearest_city_distance, "Player::ai_propaganda_target");
		const int32_t units =
		    civ3::map::count_units_at(rules_state, int32_t{city->x}, int32_t{city->y}, 4, static_cast<int32_t>(none), 0, static_cast<int32_t>(none));
		if (units == 0) v = (v * 3) / 2;
		else if (units == 2) v = (v * 3) / 4;
		else if (units == 3) v = (v * 2) / 3;
		else if (units >= 4) v /= 2;
		if (city->id == player(rules_state, city->owner)->capital)
			v /= 2;
		if (static_cast<uint32_t>(city->count_improvements_with_flag(rules_state, propaganda_flag))) v = (v * 2) / 3;
		if (city->status & City::celebrating) v = (v * 3) / 4;
		if (city->status & City::civil_disorder) v = (v * 3) / 2;
		if (v > best) {
			best = v;
			found = city;
		}
	}
	return found ? found->id : -1;
}

// A nuclear weapon (ability 0x10), or a bombard of a cruise missile (3).
bool civ3::Unit::has_military_ability(civ3::GameState& rules_state) {
	Unit* u = this;
	if (u->has_ability(rules_state, UnitType::nuclear)) return true;
	return civ3::scenario::unit_type(rules_state, u->type)->bombard_strength > 0 && u->has_ability(rules_state, UnitType::cruise_missile);
}

