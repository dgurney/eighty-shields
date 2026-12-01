// Unit* attribute, visibility, army, and escorter queries.

#include "civ3/globals.h"
#include "civ3/game/scenario.h"
#include "civ3/exe_names.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/experience.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/game/state.h"

namespace {
namespace source_literals {

CIV3_LITERAL(float_one_sixth, float, 0x1.5555560000000p-3f);

} // namespace source_literals
} // namespace

namespace {

using civ3::IdList;
using civ3::Map;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::UnitType;
using civ3::units::Stack;
constexpr int32_t no_type = -1;
constexpr int32_t most_moves = 9999;
constexpr uint32_t rests = 1;
// Center tile plus first two rings checked for line of sight and detecting invisible units.
constexpr int32_t sight_tiles = 25;
constexpr int32_t state_0f = 0x0f;
constexpr uint32_t teleport_action = 1u << 15;
constexpr uint32_t precision_strike_tech = 0x80;

int32_t road_rate(civ3::GameState& rules_state) { return rules_state.scenario.rules.road_movement_rate; }

int32_t race_of(civ3::GameState& rules_state, int32_t player) {
	return civ3::player(rules_state, static_cast<uint32_t>(player))->race;
}
uint32_t contact_of(civ3::GameState& rules_state, int32_t player, int32_t other) {
	return civ3::player(rules_state, static_cast<uint32_t>(player))->contact[other];
}

bool type_has(civ3::GameState& rules_state, int32_t type, uint32_t ability) {
	return civ3::scenario::unit_type(rules_state, type)->has_ability(static_cast<int32_t>(ability));
}

bool unit_has(civ3::GameState& rules_state, Unit* u, uint32_t ability) {
	return u->has_ability(rules_state, static_cast<int32_t>(ability));
}

template <class F> void each_in_army(civ3::GameState& rules_state, Unit* u, const Stack& s, bool tile_at, F&& f) {
	Map* map = &rules_state.scenario.map;
	const int32_t x = u->x, y = u->y;
	if (!map->in_bounds(x, y)) return;
	Tile* t = tile_at ? civ3::map::tile_at(rules_state, x, y)
	                       : map->tile_at(rules_state, x, y);
	for (int32_t slot = s.first(rules_state, t); slot != -1; slot = s.after(rules_state)) {
		Unit* other = civ3::find_unit(rules_state, slot);
		if (other && other->container == u->id) f(other);
	}
}

// Rounded mean of an army's member strengths, or -1 if empty.
int32_t mean(int32_t sum, int32_t count) {
	if (sum == -1) return -1;
	return static_cast<int32_t>(static_cast<uint32_t>(sum) + static_cast<uint32_t>(count / 2)) / count;
}

template <auto strength> int32_t army_strength(civ3::GameState& rules_state, Unit* u) {
	if (!unit_has(rules_state, u, UnitType::army)) return -1;
	int32_t sum = -1, count = 0;
	int32_t s_storage{};
	const Stack s{&s_storage};
	each_in_army(rules_state, u, s, false, [&](Unit* other) {
		++count;
		const int32_t v = (other->*strength)(rules_state);
		sum = sum == -1 ? v : static_cast<int32_t>(static_cast<uint32_t>(sum) + static_cast<uint32_t>(v));
	});
	return mean(sum, count);
}

uint32_t escorter_slots(Unit* u) {
	return static_cast<uint32_t>(reinterpret_cast<uint8_t*>(u->escorters.last()) - reinterpret_cast<uint8_t*>(u->escorters.first())) / 4;
}
int32_t escorter_at(Unit* u, uint32_t k) { return u->escorters.first()[static_cast<int32_t>(k)]; }

} // namespace

bool civ3::Unit::has_ability(civ3::GameState& rules_state, int32_t ability) {
	Unit* u = this;
	const int32_t of_army = static_cast<uint32_t>(ability) != UnitType::army ? u->army_type(rules_state) : no_type;
	if (type_has(rules_state, u->type, static_cast<uint32_t>(ability))) return true;
	return of_army != no_type && type_has(rules_state, of_army, static_cast<uint32_t>(ability));
}

uint8_t civ3::Unit::ignores_movement_cost(civ3::GameState& rules_state, int32_t terrain) {
	Unit* u = this;
	const int32_t of_army = u->army_type(rules_state);
	const uint8_t own = civ3::scenario::unit_type(rules_state, u->type)->ignore_movement_cost[static_cast<uint32_t>(terrain)];
	if (of_army == no_type) return own;
	return own || civ3::scenario::unit_type(rules_state, of_army)->ignore_movement_cost[static_cast<uint32_t>(terrain)];
}

int32_t civ3::Unit::army_type(civ3::GameState& rules_state) {
	Unit* u = this;
	if (!unit_has(rules_state, u, UnitType::army)) return no_type;
	Map* map = &rules_state.scenario.map;
	const int32_t x = u->x, y = u->y;
	if (x < 0 || x >= map->width || y < 0 || y >= map->height) return no_type;
	Tile* t = map->tile_at(rules_state, x, y);
	int32_t s_storage{};
	const Stack s{&s_storage};
	int32_t type = no_type;
	for (int32_t slot = s.first(rules_state, t); slot != -1; slot = s.after(rules_state)) {
		Unit* other = civ3::find_unit(rules_state, slot);
		if (!other || other == u) continue;
		Unit* container = civ3::find_unit(rules_state, other->container);
		if (!container || !unit_has(rules_state, container, UnitType::army) || container != u) continue;
		if (type == no_type) type = other->type;
		else if (type != other->type) return no_type;
	}
	return type;
}

Unit* civ3::Unit::containing_army(civ3::GameState& rules_state) {
	Unit* u = this;
	Unit* container = civ3::find_unit(rules_state, u->container);
	if (container && type_has(rules_state, container->type, UnitType::army)) return container;
	return nullptr;
}

int32_t civ3::Unit::escorted_unit() {
	Unit* u = this;
	return u->escortee;
}

int32_t civ3::Unit::escorter_count(civ3::GameState& rules_state, bool here) {
	Unit* u = this;
	int32_t n = 0;
	if (!u->escorters.first()) return 0;
	for (uint32_t k = 0; k < escorter_slots(u); ++k) {
		const int32_t id = escorter_at(u, k);
		if (id == -1) continue;
		Unit* other = civ3::find_unit(rules_state, id);
		if (!other) continue;
		if (!here || (u->x == other->x && u->y == other->y)) ++n;
	}
	return n;
}

int32_t civ3::Unit::next_escorter(int32_t* walk, bool first) {
	Unit* u = this;
	int32_t& slot = (*walk);
	if (first) slot = -1;
	if (u->escorters.first()) {
		for (uint32_t k = static_cast<uint32_t>(slot) + 1; k < escorter_slots(u); ++k) {
			if (escorter_at(u, k) == -1) continue;
			slot = static_cast<int32_t>(k);
			return escorter_at(u, k);
		}
	}
	slot = -1;
	return -1;
}

bool civ3::Unit::has_escorter(int32_t id) {
	Unit* u = this;
	if (!u->escorters.first()) return false;
	for (uint32_t k = 0; k < escorter_slots(u); ++k)
		if (escorter_at(u, k) == id) return true;
	return false;
}

int32_t civ3::Unit::shield_cost(civ3::GameState& rules_state, bool tenth) {
	Unit* u = this;
	const int32_t cost = civ3::scenario::unit_type(rules_state, u->type)->shield_cost;
	return tenth ? cost / 10 : cost;
}

bool civ3::Unit::may_teleport(civ3::GameState& rules_state) {
	Unit* u = this;
	return u->container == -1 && (civ3::scenario::unit_type(rules_state, u->type)->actions[UnitType::special_actions] & teleport_action) != 0;
}

bool civ3::Unit::can_precision_strike(civ3::GameState& rules_state) {
	Unit* u = this;
	return player(rules_state, static_cast<uint32_t>(u->owner))->knows_tech_with_flags(rules_state, precision_strike_tech);
}

int32_t civ3::Unit::max_move_points(civ3::GameState& rules_state) {
	Unit* u = this;
	int32_t s_storage{};
	const Stack s{&s_storage};
	const auto by_type = [&] {
		return civ3::scenario::unit_type(rules_state, u->type)->UnitType::max_move_points(rules_state, u->owner);
	};
	if (!unit_has(rules_state, u, UnitType::army)) return by_type();
	int32_t fewest = -1;
	each_in_army(rules_state, u, s, false, [&](Unit* other) {
		const auto moves = [&] { return other->max_move_points(rules_state); };
		if (fewest == -1) {
			fewest = moves();
		} else if (fewest >= moves()) {
			fewest = moves();
		}
	});
	const int32_t moves = static_cast<int32_t>(static_cast<uint32_t>(fewest) + static_cast<uint32_t>(road_rate(rules_state)));
	return moves == -1 ? by_type() : moves;
}

int32_t civ3::Unit::max_hit_points(civ3::GameState& rules_state) {
	Unit* u = this;
	int32_t hp = -1;
	if (unit_has(rules_state, u, UnitType::army)) {
		int32_t s_storage{};
		const Stack s{&s_storage};
		each_in_army(rules_state, u, s, true, [&](Unit* other) {
			const int32_t v = other->max_hit_points(rules_state);
			hp = hp == -1 ? v : static_cast<int32_t>(static_cast<uint32_t>(hp) + static_cast<uint32_t>(v));
		});
	}
	if (hp == -1) {
		const auto levels = rules_state.scenario.experience;
		hp = levels[static_cast<uint32_t>(u->experience)].base_hit_points;
	}
	const int32_t full =
		static_cast<int32_t>(static_cast<uint32_t>(hp) + static_cast<uint32_t>(civ3::scenario::unit_type(rules_state, u->type)->hit_point_bonus));
	return full > 1 ? full : 1;
}

int32_t civ3::Unit::attack_strength(civ3::GameState& rules_state) {
	Unit* u = this;
	const int32_t mean = army_strength<&Unit::attack_strength>(rules_state, u);
	return mean != -1 ? mean : civ3::scenario::unit_type(rules_state, u->type)->attack;
}

// Halving applies only to a unit's own defence, not an army's mean.
int32_t civ3::Unit::defence_strength(civ3::GameState& rules_state) {
	Unit* u = this;
	const int32_t mean = army_strength<&Unit::defence_strength>(rules_state, u);
	if (mean != -1) return mean;
	const int32_t d = civ3::scenario::unit_type(rules_state, u->type)->defence;
	return u->unknown_1ed && d > 1 ? d >> 1 : d;
}

bool civ3::Unit::can_see_tile(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	Map* map = &rules_state.scenario.map;
	const int32_t ux = u->x, uy = u->y;
	const auto d = map->distance_sum(ux, uy, x, y);
	UnitType* type = civ3::scenario::unit_type(rules_state, u->type);
	if (type->unit_class == UnitType::sea && (u->state == fortified || u->state == state_0f) && d <= 3) {
		const auto tile = [&](int32_t tx, int32_t ty) { return map->tile_at(rules_state, tx, ty); };
		const auto landmass = [&](Tile* t) { return static_cast<int16_t>(t->get_landmass()); };
		if (static_cast<uint8_t>(tile(x, y)->is_water())) {
			if (landmass(tile(x, y)) == landmass(tile(ux, uy))) return true;
		}
	}
	if (d > 2) return false;
	const int32_t of_army = u->army_type(rules_state);
	if (type_has(rules_state, u->type, UnitType::radar)) return true;
	if (of_army != no_type && type_has(rules_state, of_army, UnitType::radar)) return true;
	const uint32_t sight = map->tile_at(rules_state, ux, uy)->sight_mask;
	const uint32_t n = static_cast<uint32_t>(map->neighbor_index(ux, uy, x, y, sight_tiles));
	return (sight & 1u << (n & 31)) != 0;
}

bool civ3::Unit::is_visible_to(civ3::GameState& rules_state, int32_t player, uint32_t unused) {
	Unit* u = this;
	int32_t s_storage = static_cast<int32_t>(unused);
	if (u->owner == player) return true;
	IdList* units = &rules_state.unit_list;
	if (u->container != -1) {
		Unit* container = find_unit(units, u->container);
		if (!container) return true;
		return container->is_visible_to(rules_state, player, unused);
	}
	const auto detects = [&](Unit* v, uint32_t ability, int32_t of_army) {
		if (of_army == no_type) return type_has(rules_state, v->type, ability);
		return type_has(rules_state, v->type, ability) || type_has(rules_state, of_army, ability);
	};
	const int32_t of_army = u->army_type(rules_state);
	if (!detects(u, UnitType::invisible, of_army)) return true;
	if (player == -1) return false;
	biq::GameSetup* setup = &rules_state.scenario.game_setup;
	const int32_t owner = u->owner;
	if (setup->civ_alliance(race_of(rules_state, owner))) {
		const int32_t ours = setup->civ_alliance(race_of(rules_state, owner));
		if (setup->civ_alliance(race_of(rules_state, player)) == ours) return true;
	}
	if (contact_of(rules_state, player, owner) & Player::military_map) return true;
	Map* map = &rules_state.scenario.map;
	const int32_t ux = u->x, uy = u->y;
	int32_t dx{};
	int32_t dy{};
	const Stack s{&s_storage};
	for (int32_t n = 1; n < sight_tiles; ++n) {
		map::neighbor_offset(n, &dx, &dy);
		int32_t x = ux + dx, y = uy + dy;
		const int32_t w = map->width, h = map->height;
		if (map->wrap_flags & Map::wraps_x) x = civ3::map::wrap_coord(x, w, true);
		if (map->wrap_flags & Map::wraps_y) y = civ3::map::wrap_coord(y, h, true);
		if (x < 0 || x >= w || y < 0 || y >= h || !map->in_bounds(x, y)) continue;
		Tile* t = map->tile_at(rules_state, x, y);
		for (int32_t slot = s.first(rules_state, t); slot != -1; slot = s.after(rules_state)) {
			Unit* other = find_unit(units, slot);
			if (!other || other->owner != player) continue;
			const int32_t its_army = other->army_type(rules_state);
			if (!detects(other, UnitType::detects_invisible, its_army)) continue;
			if (other->can_see_tile(rules_state, ux, uy)) return true;
		}
	}
	return false;
}

int32_t civ3::Unit::fortification_bonus(civ3::GameState& rules_state) {
	Unit* u = this;
	Unit* outer = u;
	for (Unit* a = outer->containing_army(rules_state); a; a = outer->containing_army(rules_state)) outer = a;
	if (civ3::scenario::unit_type(rules_state, outer->type)->unit_class != UnitType::land) return 0;
	Map* map = &rules_state.scenario.map;
	Tile* t = map->tile_at(rules_state, outer->x, outer->y);
	if (static_cast<uint8_t>(t->is_water())) return 0;
	if (outer->state != Unit::fortified) return 0;
	if (outer->moves_left(rules_state) <= 0) return 0;
	return rules_state.scenario.rules.fortification_defence_bonus;
}

int32_t civ3::Unit::moves_left(civ3::GameState& rules_state) {
	Unit* u = this;
	const int32_t used = u->moves_used;
	const auto v = static_cast<int32_t>(static_cast<uint32_t>(u->max_move_points(rules_state)) - static_cast<uint32_t>(used));
	return v < 0 ? 0 : v > most_moves ? most_moves : v;
}

bool civ3::Unit::is_leader(civ3::GameState& rules_state) {
	Unit* u = this;
	const int32_t of_army = u->army_type(rules_state);
	if (type_has(rules_state, u->type, UnitType::great_leader)) return true;
	return of_army != no_type && type_has(rules_state, of_army, UnitType::great_leader);
}

bool civ3::Unit::is_at(int32_t x, int32_t y) {
	Unit* u = this;
	return u->x == x && u->y == y;
}

bool civ3::Unit::owner_on_military_map_of(civ3::GameState& rules_state, int32_t player) {
	Unit* u = this;
	return (contact_of(rules_state, player, u->owner) & Player::military_map) != 0;
}

bool civ3::Unit::can_move(civ3::GameState& rules_state) {
	Unit* u = this;
	if (!(rules_state.game.human_players & 1u << (player(rules_state, static_cast<uint32_t>(u->owner))->id & 31))) return false;
	if (u->automated || u->state != Unit::no_orders) return false;
	if (u->moves_left(rules_state) == 0) return false;
	return !u->group_move;
}

void civ3::Unit::skip_turn(civ3::GameState& rules_state) {
	Unit* u = this;
	if (u->damage > 0 && u->moves_used == 0) u->status |= rests;
	u->moves_used = u->max_move_points(rules_state);
}

int32_t civ3::Unit::upgrade_type(civ3::GameState& rules_state) {
	Unit* u = this;
	City* city = map::city_at(rules_state, u->x, u->y);
	if (!city) return no_type;
	return city->upgrade_type(rules_state, u->type);
}

// Army attack/defence bonus: one-sixth of member strengths, accumulated as float.
int32_t civ3::Unit::army_bonus(civ3::GameState& rules_state, bool defending) {
	Unit* u = this;
	Unit* a = u;
	if (!unit_has(rules_state, u, UnitType::army)) {
		Unit* container = civ3::find_unit(rules_state, u->container);
		if (!container || !unit_has(rules_state, container, UnitType::army)) return 0;
		a = civ3::find_unit(rules_state, u->container);
	}
	if (!a) return 0;
	Map* map = &rules_state.scenario.map;
	const int32_t x = u->x, y = u->y;
	if (!map->in_bounds(x, y)) return 0;
	int32_t s_storage{};
	const Stack s{&s_storage};
	Tile* t = map->tile_at(rules_state, x, y);
	float sum = 0;
	int32_t count = 0;
	for (int32_t slot = s.first(rules_state, t); slot != -1; slot = s.after(rules_state)) {
		Unit* v = civ3::find_unit(rules_state, slot);
		if (!v || v->container != a->id) continue;
		++count;
		const int32_t strength =
			defending ? v->defence_strength(rules_state) : v->attack_strength(rules_state);
		sum = static_cast<float>(static_cast<double>(strength) + static_cast<double>(sum));
	}
	if (count == 0) return 0;
	return civ3::ftol(static_cast<double>(sum) * static_cast<double>(::source_literals::float_one_sixth.get()));
}

// Network battle opponent reference (0x005b2820, 0x005b2800).
int32_t civ3::Unit::set_opponent(Unit* other) {
	const int32_t id = other ? other->id : 0;
	opponent = other ? id : -1;
	return id;
}

Unit* civ3::Unit::get_opponent(civ3::GameState& rules_state) {
	return find_unit(&rules_state.unit_list, opponent);
}

int32_t civ3::biq::UnitType::max_move_points(civ3::GameState& rules_state, int32_t owner) {
	UnitType* t = this;
	uint32_t moves = static_cast<uint32_t>(t->movement) * static_cast<uint32_t>(road_rate(rules_state));
	if (owner > 0 && t->unit_class == UnitType::sea) {
		Player* p = civ3::player(rules_state, static_cast<uint32_t>(owner));
		civ3::City* any(0);
		if (p->count_wonders_with_flag(rules_state, uint32_t{Building::plus_one_ship_movement}, any) > 0)
			moves += static_cast<uint32_t>(road_rate(rules_state));
		if (p->count_wonders_with_flag(rules_state, uint32_t{Building::plus_two_ship_movement}, any) > 0)
			moves += 2 * static_cast<uint32_t>(road_rate(rules_state));
		Civilization* civ =
			&rules_state.scenario.civilizations[static_cast<uint32_t>(race_of(rules_state, owner))];
		if (static_cast<uint8_t>(civ->has_trait(static_cast<int32_t>(Civilization::seafaring))))
			moves += static_cast<uint32_t>(road_rate(rules_state));
	}
	return static_cast<int32_t>(moves);
}

