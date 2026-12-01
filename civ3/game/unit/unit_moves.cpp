// The units' rules of moving between tiles and of transport
// (civ3/include/civ3/game/unit.h):
// whether a unit can step to a neighbouring tile, and why not, whether it can
// board a transport, which one, and whether what it carries can go ashore.
//
// Where the original passes the address of a local or of an argument slot
// (the walks' next slots, neighbor_offset's offsets, the holders' array), it
// stays where the original has it, and the calls are below it; what else the
// original keeps in its argument slots, which its `ret` pops, nothing reads.

#include "civ3/game/unit_state.h"
#include "civ3/game/interface.h"
#include "civ3/engine/state.h"
#include "civ3/engine/text.h"
#include "civ3/engine/files.h"
#include "civ3/globals.h"
#include "civ3/game/scenario.h"
#include "civ3/source_literals.h"
#include "civ3/exe_names.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/game/state.h"

namespace {
namespace source_literals {

CIV3_STRING(str_select_transport, "SELECT_TRANSPORT");

} // namespace source_literals
} // namespace

namespace {

using civ3::IdList;
using civ3::Map;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::Terrain;
using civ3::biq::UnitType;
using civ3::units::Stack;
constexpr int32_t no_type = -1;
// The status bit of a unit that has attacked this turn.
constexpr uint32_t has_attacked = 4;
// The small wonder flag that lets an army carry one more unit.
constexpr uint32_t carries_one_more = 4;
// The moves left are clamped to this.
constexpr int32_t most_moves = 9999;

// The tile's index, as the original inlines tile_at's: unchecked.

int32_t terrain_type(Tile* t) {
	return static_cast<int32_t>(t->terrain_type());
}

bool type_has(civ3::GameState& rules_state, int32_t type, uint32_t ability) {
	return civ3::scenario::unit_type(rules_state, type)->has_ability(static_cast<int32_t>(ability));
}
// What the original inlines of has_ability: the unit's type's ability, or the
// type of its army's units (army_type, which the caller asks), for every
// ability.
bool type_or_army_has(civ3::GameState& rules_state, Unit* u, int32_t of_army, uint32_t ability) {
	if (type_has(rules_state, u->type, ability)) return true;
	return of_army != no_type && type_has(rules_state, of_army, ability);
}

bool ability_of(civ3::GameState& rules_state, Unit* u, uint32_t ability) {
	return u->has_ability(rules_state, static_cast<int32_t>(ability));
}
int32_t army_type_of(civ3::GameState& rules_state, Unit* u) { return u->army_type(rules_state); }
int32_t attack_of(civ3::GameState& rules_state, Unit* u) {
	return u->attack_strength(rules_state);
}
int32_t defence_of(civ3::GameState& rules_state, Unit* u) {
	return u->defence_strength(rules_state);
}

// Its moves left this turn, as clamp_int(max_move_points - moves_used, 0,
// 9999) gives them.
int32_t inlined_moves_left(civ3::GameState& rules_state, Unit* u, int32_t used) {
	const auto v = static_cast<int32_t>(static_cast<uint32_t>(u->max_move_points(rules_state)) -
	                                    static_cast<uint32_t>(used));
	return v < 0 ? 0 : v > most_moves ? most_moves : v;
}

// The room left on a transport: its capacity less what it carries, asked in
// the original's order.
int32_t room(civ3::GameState& rules_state, Unit* t) {
	const auto has = static_cast<uint32_t>(t->capacity(rules_state));
	const auto used = static_cast<uint32_t>(t->carried_count(rules_state));
	return static_cast<int32_t>(has - used);
}

// The game's temporary string, appended to as the original inlines strcat.
void append(const char* s) {
	uint8_t* end = reinterpret_cast<uint8_t*>(civ3::temp_str().ptr());
	while ((*end)) end += 1;
	const uint8_t* from = reinterpret_cast<const uint8_t*>(s);
	uint8_t b;
	do {
		b = (*from);
		from += 1;
		(*end) = b;
		end += 1;
	} while (b);
}

} // namespace

int32_t civ3::Unit::capacity(civ3::GameState& rules_state) {
	Unit* u = this;
	const int32_t of_type = civ3::scenario::unit_type(rules_state, u->type)->capacity;
	if (!ability_of(rules_state, u, UnitType::army)) return of_type;
	Player* p = player(rules_state, static_cast<uint32_t>(u->owner));
	if (p->count_wonders_with_small_flag(rules_state, carries_one_more, nullptr) <= 0) return of_type;
	return civ3::scenario::unit_type(rules_state, u->type)->capacity + 1;
}

// The walk's next slot is a local 8 below the entry esp, as in the
// original's frame.
int32_t civ3::Unit::carried_count(civ3::GameState& rules_state) {
	Unit* u = this;
	Map* map = &rules_state.scenario.map;
	const int32_t x = u->x, y = u->y;
	if (!map->in_bounds(x, y)) return 0;
	int32_t s_storage{};
	const Stack s{&s_storage};
	IdList* units = &rules_state.unit_list;
	int32_t n = 0;
	for (int32_t slot = s.first(rules_state, map->tile_at(rules_state, x, y)); slot != -1; slot = s.after(rules_state)) {
		Unit* v = find_unit(units, slot);
		if (v && v->container == u->id) n += v->carried_count(rules_state) + 1;
	}
	return n;
}

int32_t civ3::Unit::holders_at(civ3::GameState& rules_state, TileHolders* out, int32_t x, int32_t y) {
	Unit* u = this;
	TileHolders* h = static_cast<TileHolders*>(out);
	h->x = x;
	h->y = y;
	h->occupier = -1;
	h->owner = -1;
	h->holder = -1;
	Map* map = &rules_state.scenario.map;
	if (!map->in_bounds(x, y)) return 1;
	h->occupier = map::occupier_at(rules_state, x, y, u->owner, false);
	if (map->tile_at(rules_state, h->x, h->y)->has_city()) {
		h->owner = map::city_owner_at(rules_state, h->x, h->y);
	} else if (static_cast<uint8_t>(map->tile_at(rules_state, h->x, h->y)->has_building())) {
		h->owner = map::building_owner_at(rules_state, h->x, h->y);
	} else {
		const bool camp = static_cast<uint8_t>(map->tile_at(rules_state, h->x, h->y)->has_camp(0));
		h->owner = camp ? 0 : -1;
	}
	h->holder = h->owner != -1 ? h->owner : h->occupier;
	return 0;
}

// What unit_holders_at finds of the n-th tile around the unit's, wrapped
// where the map wraps. The offsets go into a local and n's slot.
int32_t civ3::Unit::holders_toward(civ3::GameState& rules_state, int32_t n, TileHolders* out) {
	Unit* u = this;
	int32_t n_slot_storage = n;
	int32_t dx_storage{};
	int32_t* const dx = &dx_storage, *dy = &n_slot_storage;
	const int32_t ux = u->x, uy = u->y;
	map::neighbor_offset(n, dx, dy);
	Map* map = &rules_state.scenario.map;
	const uint32_t wraps = map->wrap_flags & 0xff;
	int32_t y = map::wrap_coord((*dy) + uy, map->height, wraps & Map::wraps_y);
	int32_t x = map::wrap_coord((*dx) + ux, map->width, wraps & Map::wraps_x);
	return u->holders_at(rules_state, out, x, y);
}

bool civ3::Unit::terrain_impassable(civ3::GameState& rules_state, int32_t terrain) {
	Unit* u = this;
	Terrain* t = civ3::scenario::terrain(rules_state, terrain);
	if (t->impassable) return true;
	const int32_t of_army = army_type_of(rules_state, u);
	return type_or_army_has(rules_state, u, of_army, UnitType::wheeled) && t->impassable_by_wheeled;
}

// The original asks army_type again for blitz.
bool civ3::Unit::can_attack_ashore(civ3::GameState& rules_state, bool again) {
	Unit* u = this;
	if (!type_or_army_has(rules_state, u, army_type_of(rules_state, u), UnitType::amphibious)) return false;
	if (attack_of(rules_state, u) <= 0) return false;
	if (!(u->status & has_attacked)) return true;
	if (type_or_army_has(rules_state, u, army_type_of(rules_state, u), UnitType::blitz)) return true;
	return again;
}

// The corners' offsets are the locals at the top of the frame, above `this`
// as in the original's.
int32_t civ3::Unit::can_pass_between(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t to_x, int32_t to_y, bool transport) {
	Unit* u = this;
	int32_t dx{};
	int32_t dy{};
	const int32_t owner = u->owner;
	if (map::city_owner_at(rules_state, to_x, to_y) == owner) return 0;
	const int32_t cls = civ3::scenario::unit_type(rules_state, u->type)->unit_class;
	if (cls == UnitType::air) return 0;
	Map* map = &rules_state.scenario.map;
	if (cls == UnitType::sea) {
		if ((map->tile_at(rules_state, x, y)->is_water() != 0) && (map->tile_at(rules_state, to_x, to_y)->is_water() != 0)) {
			const auto n = map->neighbor_index(x, y, to_x, to_y, 9);
			if (n == 2 || n == 4 || n == 6 || n == 8) {
				// The two tiles a diagonal step passes between: the
				// neighbours before and after it, n - 2 and n (mod 8).
				const auto corner = [&](int32_t k) {
					map::neighbor_offset(k % 8 + 1, &dx, &dy);
					const int32_t cx = map->wrap_x(x + dx);
					const int32_t cy = map->wrap_y(y + dy);
					return std::pair{cx, cy};
				};
				const auto [ax, ay] = corner(n + 6);
				const auto [bx, by] = corner(n);
				const auto water_at = [&](int32_t cx, int32_t cy) {
					return map->in_bounds(cx, cy) && (map->tile_at(rules_state, cx, cy)->is_water() != 0);
				};
				if (!water_at(ax, ay) && !water_at(bx, by)) return 2;
			}
		}
		if (!transport || !u->can_disembark_anything(rules_state, to_x, to_y)) {
			if (!(map->tile_at(rules_state, to_x, to_y)->is_water() != 0)) return 2;
		}
		Terrain* t = civ3::scenario::terrain(rules_state, terrain_type(map->tile_at(rules_state, to_x, to_y)));
		if (!t->impassable) {
			if (!ability_of(rules_state, u, UnitType::wheeled) || !t->impassable_by_wheeled) return 0;
		}
		return 4;
	}
	if ((map->tile_at(rules_state, to_x, to_y)->is_water() != 0)) {
		if (!u->select_transport(rules_state, to_x, to_y, false) || !transport) return 3;
	}
	Terrain* t = civ3::scenario::terrain(rules_state, terrain_type(map->tile_at(rules_state, to_x, to_y)));
	if (!t->impassable) {
		const int32_t of_army = army_type_of(rules_state, u);
		if (!type_or_army_has(rules_state, u, of_army, UnitType::wheeled) || !t->impassable_by_wheeled) return 0;
	}
	const auto road = [&](int32_t tx, int32_t ty) {
		return static_cast<uint8_t>(map->tile_at(rules_state, tx, ty)->has_road(rules_state, 0));
	};
	if (road(to_x, to_y) && road(x, y)) return 0;
	return 1;
}

// The frame: dx at the bottom and above it what unit_holders_at finds of the
// tile in the direction (its place, the player whose units are there, the
// owner of its city, colony or camp, and the first of those), dy in the
// direction's argument slot, and the walk's next slot in the last argument's.
int32_t civ3::Unit::can_move_to_adjacent_tile(civ3::GameState& rules_state, int32_t direction, bool amphibious_attack) {
	Unit* u = this;
	int32_t flag_slot = static_cast<int32_t>(amphibious_attack);
	int32_t dir_slot = direction;
	int32_t dx{};
	TileHolders found_storage{};
	TileHolders* found = &found_storage;
	Map* map = &rules_state.scenario.map;
	const int32_t owner = u->owner;
	map::neighbor_offset(direction, &dx, &dir_slot);
	const int32_t nx = map->wrap_x(u->x + dx);
	const int32_t ny = map->wrap_y(u->y + dir_slot);
	if (u->holders_at(rules_state, found, nx, ny) == 1)
		return 0x10;
	const auto water = static_cast<uint8_t>(map::tile_at(rules_state, u->x, u->y)->is_water());
	if (inlined_moves_left(rules_state, u, u->moves_used) == 0) return 2;
	const auto has = [&](uint32_t ability) { return ability_of(rules_state, u, ability); };
	const auto attack = [&] { return attack_of(rules_state, u); };
	const auto attacked = [&] { return (u->status & has_attacked) && !has(UnitType::blitz); };
	// Whether its type or its army's has hidden nationality.
	const auto hidden = [&] { return type_or_army_has(rules_state, u, army_type_of(rules_state, u), UnitType::hidden_nationality); };
	const auto peaceful = [&](int32_t other) { return other > 0 && other != owner && !civ3::player(rules_state, owner)->is_at_war_with(other); };
	const bool land = civ3::scenario::unit_type(rules_state, u->type)->unit_class == UnitType::land;
	const int32_t holder = found->owner;
	if (holder != -1 && holder != owner) {
		if (attack() == 0) return 3;
		if (!land) return 4;
		if (water) {
			if (!has(UnitType::amphibious) || attack() <= 0) return 5;
			if ((u->status & has_attacked) && !has(UnitType::blitz) && !amphibious_attack) return 5;
		}
		const bool city = map->tile_at(rules_state, found->x, found->y)->has_city();
		if (attacked()) {
			if (city || !hidden()) return 8;
		}
		if (!attacked() && city && hidden()) {
			has(UnitType::hidden_nationality);
			if (peaceful(holder)) return 0x0a;
		}
	}
	const int32_t occupier = found->occupier;
	if (occupier != -1 && occupier != owner) {
		if (attack() == 0) return 7;
		bool walk = false, done = false;
		if (land && water) {
			if (has(UnitType::amphibious) && attack() > 0) {
				if (!(u->status & has_attacked)) done = true;
				else if (!has(UnitType::blitz)) walk = true;
			} else {
				walk = true;
			}
		}
		if (walk) {
			IdList* units = &rules_state.unit_list;
			const auto next = [&](int32_t slot) {
				return rules_state.tile_units.get(slot, &flag_slot);
			};
			for (auto slot = civ3::map::first_unit_at(rules_state, found->x, found->y, &flag_slot);
			     slot != -1; slot = next(static_cast<int32_t>(flag_slot))) {
				Unit* v{static_cast<Unit*>((id_list::object(units, slot)))};
				if (v && v->owner != owner && defence_of(rules_state, v) > 0) return 6;
			}
		}
		if (!done && attacked()) return 8;
	}
	switch (u->can_pass_between(rules_state, u->x, u->y, found->x, found->y, true)) {
	case 1: return 0x0c;
	case 2: return 0x0d;
	case 3: return 0x0f;
	case 4: return 0x11;
	default: break;
	}
	const int32_t first = found->holder;
	if (hidden()) return 0;
	return peaceful(first) ? 9 : 0;
}

// The frame: what unit_holders_at finds of (x, y), 0x14 below the entry
// esp, and the walk of its units' next slot in y's argument slot.
int32_t civ3::Unit::can_teleport_to(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	int32_t y_slot = y;
	civ3::TileHolders holders{};
	TileHolders* h = &holders;
	Map* map = &rules_state.scenario.map;
	const int32_t owner = u->owner;
	if (u->holders_at(rules_state, h, x, y) == 1) return 0x10;
	const bool water = (map->tile_at(rules_state, u->x, u->y)->is_water() != 0);
	if (inlined_moves_left(rules_state, u, u->moves_used) == 0) return 2;
	const auto has = [&](uint32_t ability) { return ability_of(rules_state, u, ability); };
	const auto attack = [&] { return attack_of(rules_state, u); };
	const bool attacked = (u->status & has_attacked) != 0;
	const bool land = civ3::scenario::unit_type(rules_state, u->type)->unit_class == UnitType::land;
	if (h->owner != -1 && h->owner != owner) {
		if (attack() == 0) return 3;
		if (!land) return 4;
		if (water) {
			if (!has(UnitType::amphibious) || attack() <= 0) return 5;
			if (attacked && !has(UnitType::blitz)) return 5;
		}
		if (attacked && !has(UnitType::blitz)) return 8;
	}
	if (h->occupier != -1 && h->occupier != owner) {
		if (attack() == 0) return 7;
		bool walk = false, landing = false;
		if (land && water) {
			if (has(UnitType::amphibious) && attack() > 0) {
				if (!attacked) landing = true;
				else if (!has(UnitType::blitz)) walk = true;
			} else {
				walk = true;
			}
		}
		if (walk && map->in_bounds(h->x, h->y)) {
			IdList* units = &rules_state.unit_list;
			const Stack s{&y_slot};
			for (int32_t slot = s.first(rules_state, map::tile_at(rules_state, h->x, h->y)); slot != -1; slot = s.after(rules_state)) {
				Unit* v{static_cast<Unit*>((id_list::object(units, slot)))};
				if (v && v->owner != owner && defence_of(rules_state, v) > 0) return 6;
			}
		}
		if (!landing && attacked && !type_or_army_has(rules_state, u, army_type_of(rules_state, u), UnitType::blitz)) return 8;
	}
	switch (u->can_pass_between(rules_state, u->x, u->y, h->x, h->y, true)) {
	case 1: return 0x0c;
	case 2: return 0x0d;
	case 3: return 0x0f;
	case 4: return 0x11;
	default: break;
	}
	if (type_or_army_has(rules_state, u, army_type_of(rules_state, u), UnitType::hidden_nationality)) return 0;
	const int32_t first = h->holder;
	return first > 0 && first != owner && !civ3::player(rules_state, owner)->is_at_war_with(first) ? 9 : 0;
}

// The walk of an army's units keeps its next slot in the passenger's
// argument slot.
bool civ3::Unit::can_load(civ3::GameState& rules_state, Unit* p) {
	Unit* t = this;
	int32_t p_slot{};
	const auto has = [&](Unit* u, uint32_t ability) { return ability_of(rules_state, u, ability); };
	if (p == t) return false;
	if (room(rules_state, t) < 0) return false;
	if (room(rules_state, t) <= 0) return false;
	if (t->container != -1) return false;
	UnitType* pt = civ3::scenario::unit_type(rules_state, p->type);
	int32_t carries = pt->capacity;
	if (has(p, UnitType::army)) {
		Player* owner = player(rules_state, static_cast<uint32_t>(p->owner));
		if (owner->count_wonders_with_small_flag(rules_state, carries_one_more, nullptr) > 0)
			carries = static_cast<int32_t>(static_cast<uint32_t>(carries) + 1);
	}
	if (carries != 0) {
		if (!has(p, UnitType::army) || has(t, UnitType::army)) return false;
		int32_t left = room(rules_state, t);
		if (left < 0) left = 0;
		else left = room(rules_state, t);
		uint32_t n = 0;
		IdList* units = &rules_state.unit_list;
		for (auto slot = civ3::map::first_unit_at(rules_state, p->x, p->y, &p_slot);
		     slot != -1; slot = rules_state.tile_units.get(p_slot, &p_slot)) {
			Unit* v{static_cast<Unit*>((id_list::object(units, slot)))};
			if (v && v->container == p->id) n += 1 + static_cast<uint32_t>(v->carried_count(rules_state));
		}
		if (left < static_cast<int32_t>(n + 1)) return false;
	}
	const int32_t p_class = pt->unit_class;
	const auto type_or_army = [&](Unit* u, uint32_t ability) {
		return type_or_army_has(rules_state, u, army_type_of(rules_state, u), ability);
	};
	UnitType* tt = civ3::scenario::unit_type(rules_state, t->type);
	if (p_class != (type_or_army(t, UnitType::carries_only_aircraft) ? UnitType::air : UnitType::land)) return false;
	if (has(t, UnitType::army) && pt->unit_class != tt->unit_class) return false;
	if (has(t, UnitType::army)) {
		if (attack_of(rules_state, p) <= 0) return false;
		if (defence_of(rules_state, p) <= 0) return false;
	}
	if (type_or_army(t, UnitType::carries_only_foot_units)) {
		if (pt->unit_class != UnitType::land || !has(p, UnitType::foot_unit)) return false;
	}
	if (type_or_army(t, UnitType::carries_only_tactical_missiles) && !type_or_army(p, UnitType::tactical_missile)) return false;
	if (has(p, UnitType::tactical_missile) && !has(t, UnitType::carries_only_tactical_missiles)) return false;
	return true;
}

// The frame: the walk's next slot, and above it the free room's text.
Unit* civ3::Unit::select_transport(civ3::GameState& rules_state, int32_t x, int32_t y, bool ask) {
	Unit* u = this;
	civ3::game::Popup popup(civ3::game::PopupKind::unit_selection);
	int32_t next{};
	int32_t number{};
	const int32_t owner = u->owner;
	const auto at_screen = [&] { return civ3::game::the_interface().screen_player() == owner; };
	if (ask && at_screen())
		popup.text(::source_literals::str_select_transport.ptr(), static_cast<int32_t>(0xFFFFFFFFu), nullptr, civ3::game::Popup::cancel);
	Map* map = &rules_state.scenario.map;
	if (!map->in_bounds(x, y)) return nullptr;
	const Stack s{&next};
	int32_t slot = s.first(rules_state, map::tile_at(rules_state, x, y));
	if (slot == -1) return nullptr;
	IdList* units = &rules_state.unit_list;
	uint32_t found = 0;
	Unit* first(0);
	do {
		Unit* v = find_unit(units, slot);
		if (v && v->owner == owner && v->can_load(rules_state, u)) {
			++found;
			if (!ask) return v;
			if (found == 1) first = v;
			if (at_screen()) {
				civ3::temp_str()[0] = 0;
				UnitType* vt = civ3::scenario::unit_type(rules_state, v->type);
				append(v->name[0] ? v->name.ptr() : vt->name.ptr());
				append(::civ3::source_literals::str_space.ptr());
				append(::civ3::source_literals::str_open_paren.ptr());

				append(civ3::the_text_buffer().check_ptr(rules_state.text_labels[static_cast<int32_t>(civ3::labels::space_available / 4)]));
				append(::civ3::source_literals::str_space.ptr());
				int32_t left = room(rules_state, v);
				left = left >= 0 ? room(rules_state, v) : 0;
				civ3::crt::write_decimal(reinterpret_cast<char*>(&number), left);
				append(reinterpret_cast<const char*>(&number));
				append(::civ3::source_literals::str_close_paren.ptr());
				popup.add_choice(civ3::temp_str().ptr(), v->id);
			}
		}
		slot = s.after(rules_state);
	} while (slot != -1);
	if (found == 0) return nullptr;
	if (found == 1 || !at_screen()) return first;
	const auto choice = popup.show();
	return find_unit(units, choice);
}

// The walk of its tile's units keeps its next slot in x's argument slot.
bool civ3::Unit::can_disembark_anything(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	int32_t x_slot = x;
	Map* map = &rules_state.scenario.map;
	if (map->in_bounds(x, y)) {
		if (type_or_army_has(rules_state, u, army_type_of(rules_state, u), UnitType::carries_only_aircraft) &&
		    !map->tile_at(rules_state, x, y)->has_city())
			return false;
	}
	if (!map->in_bounds(u->x, u->y)) return false;
	const Stack s{&x_slot};
	IdList* units = &rules_state.unit_list;
	for (int32_t slot = s.first(rules_state, map->tile_at(rules_state, u->x, u->y)); slot != -1; slot = s.after(rules_state)) {
		Unit* v = find_unit(units, slot);
		if (!v || v->container != u->id) continue;
		if (!map->in_bounds(x, y)) return true;
		if (v->x == x && v->y == y) return true;
		Terrain* t = civ3::scenario::terrain(rules_state, terrain_type(map->tile_at(rules_state, x, y)));
		if (t->impassable) continue;
		if (ability_of(rules_state, v, UnitType::wheeled) && t->impassable_by_wheeled) continue;
		if (inlined_moves_left(rules_state, v, v->moves_used) <= 0) continue;
		const int32_t holder = map::holder_at(rules_state, x, y, -1, true);
		if (holder == -1 || holder == v->owner) return true;
		if (!ability_of(rules_state, v, UnitType::amphibious)) continue;
		if (attack_of(rules_state, v) <= 0) continue;
		if (!(v->status & has_attacked)) return true;
		if (ability_of(rules_state, v, UnitType::blitz)) return true;
	}
	return false;
}

