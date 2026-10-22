// The units' rules of moving between tiles and of transport
// (civ3/include/civ3/game/unit.h, docs/re/units.md, "Moving and transport"):
// whether a unit can step to a neighbouring tile, and why not, whether it can
// board a transport, which one, and whether what it carries can go ashore.
// The code is the same in both releases but for the registers and frames
// below.
//
// The unit queries they call save callee-saved registers where the game's
// date reads them (units::Holding): has_ability and army_type ebx (Steam's)
// and edi, max_move_points all four, the strengths and is_visible_to edi.
// So every call is at the original's depth, and those hold the registers the
// original holds there. Where the original passes the address of a local or
// of an argument slot (the walks' next slots, neighbor_offset's offsets), it
// stays where the original has it; what else the original keeps in its
// argument slots, which its `ret` pops, nothing reads.

#include "civ3/game/biq/terrain.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

CIV3_RECOMPILED(map_neighbor_index);
CIV3_RECOMPILED(unit_capacity);
CIV3_RECOMPILED(unit_carried_count);
CIV3_RECOMPILED(unit_holders_at);
CIV3_RECOMPILED(tile_first_unit_at);
CIV3_RECOMPILED(popup_set_text_key);
CIV3_RECOMPILED(popup_add_choice);
CIV3_RECOMPILED(popup_show);
CIV3_RECOMPILED(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(_itoa);

namespace {

using civ3::IdList;
using civ3::Map;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::Terrain;
using civ3::biq::UnitType;
using civ3::units::Holding;
using civ3::units::holding;
using civ3::units::Stack;
using rc::Cpu;

constexpr int32_t no_type = -1;
// The abilities they test (UnitType's index).
constexpr uint32_t wheeled = 0, foot_unit = 1, blitz = 2, amphibious = 6, carries_only_aircraft = 8,
                   carries_only_foot_units = 0x0e, hidden_nationality = 0x11, army = UnitType::army,
                   tactical_missile = 0x17, carries_only_tactical_missiles = 0x18;
// The status bit of a unit that has attacked this turn.
constexpr uint32_t has_attacked = 4;
// The small wonder flag that lets an army carry one more unit.
constexpr uint32_t carries_one_more = 4;
// The moves left are clamped to this.
constexpr int32_t most_moves = 9999;

UnitType type_of(const Cpu& c, int32_t type) {
	return civ3::Ptr<UnitType>(c.mem, civ3::globals::scenario_unit_types)[static_cast<uint32_t>(type)];
}
Terrain terrain_of(const Cpu& c, int32_t terrain) {
	return civ3::Ptr<Terrain>(c.mem, civ3::globals::scenario_terrains)[static_cast<uint32_t>(terrain)];
}

// The tile's index, as the original inlines tile_at's: unchecked.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) +
	                             ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(Cpu& c, uint32_t depth, const Map& map, int32_t x, int32_t y) {
	return civ3::direct_at<civ3::map::tile>(c, depth, map, tile_index(map, x, y));
}
bool on_map(const Map& map, int32_t x, int32_t y) { return x >= 0 && x < map.width() && y >= 0 && y < map.height(); }

bool is_water(Cpu& c, uint32_t depth, const Tile& t) {
	return static_cast<uint8_t>(civ3::virtual_at(c, depth, t.addr, Tile::is_water));
}
int32_t terrain_type(Cpu& c, uint32_t depth, const Tile& t) {
	return static_cast<int32_t>(civ3::virtual_at(c, depth, t.addr, Tile::terrain_type));
}

bool type_has(Cpu& c, uint32_t depth, int32_t type, uint32_t ability) {
	return civ3::direct_at<civ3::biq::unit_type::has_ability>(c, depth, type_of(c, type), static_cast<int32_t>(ability));
}
// What the original inlines of has_ability: the unit's type's ability, or the
// type of its army's units (army_type, which the caller asks), for every
// ability.
bool type_or_army_has(Cpu& c, uint32_t depth, const Unit& u, int32_t of_army, uint32_t ability) {
	if (type_has(c, depth, u.type(), ability)) return true;
	return of_army != no_type && type_has(c, depth, of_army, ability);
}

bool ability_of(Cpu& c, uint32_t depth, const Unit& u, uint32_t ability) {
	return civ3::direct_at<civ3::units::has_ability>(c, depth, u, static_cast<int32_t>(ability));
}
int32_t army_type_of(Cpu& c, uint32_t depth, const Unit& u) { return civ3::direct_at<civ3::units::army_type>(c, depth, u); }
int32_t attack_of(Cpu& c, uint32_t depth, const Unit& u) {
	return civ3::direct_at<civ3::units::attack_strength>(c, depth, u);
}
int32_t defence_of(Cpu& c, uint32_t depth, const Unit& u) {
	return civ3::direct_at<civ3::units::defence_strength>(c, depth, u);
}

// Its moves left this turn, as clamp_int(max_move_points - moves_used, 0,
// 9999) gives them.
int32_t moves_left(Cpu& c, uint32_t depth, const Unit& u, int32_t used) {
	const auto v = static_cast<int32_t>(static_cast<uint32_t>(civ3::direct_at<civ3::units::max_move_points>(c, depth, u)) -
	                                    static_cast<uint32_t>(used));
	return v < 0 ? 0 : v > most_moves ? most_moves : v;
}

// The room left on a transport: capacity less what it carries, called in
// each release's order, as the original's free room is computed twice.
struct Room {
	int32_t capacity, carried;
	int32_t left() const { return static_cast<int32_t>(static_cast<uint32_t>(capacity) - static_cast<uint32_t>(carried)); }
};
template <class OnCapacity> Room room(Cpu& c, uint32_t depth, const Unit& t, OnCapacity&& on_capacity) {
	Room r{};
	const auto capacity = [&] {
		return static_cast<int32_t>(on_capacity(r, [&] { return civ3::method_at(c, depth, civ3_unit_capacity, t.addr); }));
	};
	const auto carried = [&] { return static_cast<int32_t>(civ3::method_at(c, depth, civ3_unit_carried_count, t.addr)); };
	if constexpr (civ3::release_is_gog) {
		r.carried = carried();
		r.capacity = capacity();
	} else {
		r.capacity = capacity();
		r.carried = carried();
	}
	return r;
}

bool at_war(const Cpu& c, int32_t player, int32_t other) {
	// The original indexes the players' at_war from the first player's.
	const uint32_t at = civ3::globals::players_at_war +
	                    static_cast<uint32_t>(player) * static_cast<uint32_t>(sizeof(civ3::Player::Layout));
	return rc::rd8(c.mem, at + static_cast<uint32_t>(other)) != 0;
}

// x halved in its low word, as the original computes a tile's index in a
// register it keeps: `mov cx, si; shr cx, 1`.
uint32_t halved(int32_t x) {
	const auto v = static_cast<uint32_t>(x);
	return (v & 0xFFFF0000) | (v & 0xFFFF) >> 1;
}
int32_t plus(int32_t a, uint32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) + b); }

// The game's temporary string, appended to as the original inlines strcat,
// and where the original's copy of a one-character string leaves edi: past
// the terminator in Steam's, at it in GOG's, which copies those as words.
uint32_t append(Cpu& c, uint32_t s) {
	uint32_t end = civ3::globals::temp_str;
	while (rc::rd8(c.mem, end)) ++end;
	uint8_t b;
	do {
		b = rc::rd8(c.mem, s++);
		rc::wr8(c.mem, end++, b);
	} while (b);
	return civ3::release_is_gog ? end - 1 : end;
}

} // namespace

namespace civ3::units {

// The corners' offsets are the locals below `this` in Steam's frame, above
// it in GOG's. The calls hold the registers has_ability and army_type save
// as the original holds them: in ebx y or the second corner's y for a sea
// unit, else the owner's upper half with to_x halved below; in edi Steam's
// to_y, GOG's to_x halved for a sea unit and `this` for the others.
int32_t can_pass_between(rc::Cpu& c, Unit u, int32_t x, int32_t y, int32_t to_x, int32_t to_y, bool transport) {
	constexpr uint32_t depth = 0x1c;
	const uint32_t dx = c.esp - off(0xc, 8), dy = c.esp - off(8, 4);
	const int32_t owner = u.owner();
	if (direct_at<map::city_owner_at>(c, depth, to_x, to_y) == owner) return 0;
	const int32_t cls = type_of(c, u.type()).unit_class();
	if (cls == UnitType::air) return 0;
	const Map map = the_map(c);
	if (cls == UnitType::sea) {
		uint32_t ebx = static_cast<uint32_t>(y);
		if (is_water(c, depth, tile_there(c, depth, map, x, y)) && is_water(c, depth, tile_there(c, depth, map, to_x, to_y))) {
			const auto n = static_cast<int32_t>(method_at(c, depth, civ3_map_neighbor_index, map.addr,
			                                              {static_cast<uint32_t>(x), static_cast<uint32_t>(y),
			                                               static_cast<uint32_t>(to_x), static_cast<uint32_t>(to_y), 9}));
			if (n == 2 || n == 4 || n == 6 || n == 8) {
				// The two tiles a diagonal step passes between: the
				// neighbours before and after it, n - 2 and n (mod 8).
				const auto corner = [&](int32_t k) {
					direct_at<map::neighbor_offset>(c, depth, k % 8 + 1, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
					const int32_t cx = direct_at<map::wrap_x>(c, depth, map, plus(x, rc::rd32(c.mem, dx)));
					const int32_t cy = direct_at<map::wrap_y>(c, depth, map, plus(y, rc::rd32(c.mem, dy)));
					return std::pair{cx, cy};
				};
				const auto [ax, ay] = corner(n + 6);
				const auto [bx, by] = corner(n);
				ebx = static_cast<uint32_t>(by);
				const auto water_at = [&](int32_t cx, int32_t cy) {
					return on_map(map, cx, cy) && is_water(c, depth, tile_there(c, depth, map, cx, cy));
				};
				if (!water_at(ax, ay) && !water_at(bx, by)) return 2;
			}
		}
		// GOG's can_disembark_anything asks army_type with the edi it gets.
		const auto disembarks = [&] {
			return holding(c, {.edi = static_cast<uint32_t>(release_is_gog ? to_x : to_y)},
			               [&] { return direct_at<can_disembark_anything>(c, depth, u, to_x, to_y); });
		};
		if (!transport || !disembarks()) {
			if (!is_water(c, depth, tile_there(c, depth, map, to_x, to_y))) return 2;
		}
		const Terrain t = terrain_of(c, terrain_type(c, depth, tile_there(c, depth, map, to_x, to_y)));
		if (!t.impassable()) {
			// GOG's edi is to_x halved in its low word, from the tile's index.
			const uint32_t edi = release_is_gog ? halved(to_x) : static_cast<uint32_t>(to_y);
			const bool on_wheels = holding(c, {.ebx = ebx, .edi = edi},
			                               [&] { return ability_of(c, depth, u, wheeled); });
			if (!on_wheels || !t.impassable_by_wheeled()) return 0;
		}
		return 4;
	}
	const uint32_t ebx = (static_cast<uint32_t>(owner) & 0xFFFF0000) | (halved(to_x) & 0xFFFF);
	const uint32_t edi = release_is_gog ? u.addr : static_cast<uint32_t>(to_y);
	if (is_water(c, depth, tile_there(c, depth, map, to_x, to_y))) {
		if (!direct_at<select_transport>(c, depth, u, to_x, to_y, false) || !transport) return 3;
	}
	const Terrain t = terrain_of(c, terrain_type(c, depth, tile_there(c, depth, map, to_x, to_y)));
	if (!t.impassable()) {
		const int32_t of_army = holding(c, {.ebx = ebx, .edi = edi}, [&] { return army_type_of(c, depth, u); });
		if (!type_or_army_has(c, depth, u, of_army, wheeled) || !t.impassable_by_wheeled()) return 0;
	}
	const auto road = [&](int32_t tx, int32_t ty) {
		return static_cast<uint8_t>(virtual_at(c, depth, tile_there(c, depth, map, tx, ty).addr, Tile::has_road, {0}));
	};
	if (road(to_x, to_y) && road(x, y)) return 0;
	return 1;
}

// The frame: dx at the bottom and above it what unit_holders_at finds of the
// tile in the direction (its place, the player whose units are there, the
// owner of its city, colony or camp, and the first of those), dy in the
// direction's argument slot, and the walk's next slot in the last argument's.
// Its calls hold in ebx y + dy with that byte or whether the tile
// has a city below, then the holder, in edi the moves it used, then
// army_type's result or the owner, and max_move_points the caller's ebp.
int32_t can_move_to_adjacent_tile(rc::Cpu& c, Unit u, int32_t direction, bool amphibious_attack) {
	constexpr uint32_t depth = 0x28;
	const uint32_t dir_slot = c.esp + 4, flag_slot = c.esp + 8;
	const uint32_t dx = c.esp - 0x18, found = c.esp - 0x14;
	const Map map = the_map(c);
	const int32_t owner = u.owner();
	direct_at<map::neighbor_offset>(c, depth, direction, gaddr<int32_t>(dx), gaddr<int32_t>(dir_slot));
	const int32_t nx = direct_at<map::wrap_x>(c, depth, map, plus(u.x(), rc::rd32(c.mem, dx)));
	const int32_t moved_y = plus(u.y(), rc::rd32(c.mem, dir_slot));
	const int32_t ny = direct_at<map::wrap_y>(c, depth, map, moved_y);
	if (method_at(c, depth, civ3_unit_holders_at, u.addr,
	              {found, static_cast<uint32_t>(nx), static_cast<uint32_t>(ny)}) == 1)
		return 0x10;
	const auto at = [&](uint32_t k) { return static_cast<int32_t>(rc::rd32(c.mem, found + 4 * k)); };
	const auto water = static_cast<uint8_t>(virtual_at(c, depth, direct_at<map::tile_at>(c, depth, u.x(), u.y()).addr,
	                                                   Tile::is_water));
	uint32_t ebx = (static_cast<uint32_t>(moved_y) & 0xFFFFFF00) | water;
	const int32_t used = u.moves_used();
	if (holding(c, {.ebx = ebx, .esi = u.addr, .edi = static_cast<uint32_t>(used)},
	            [&] { return moves_left(c, depth + 8, u, used); }) == 0)
		return 2;
	uint32_t edi = static_cast<uint32_t>(used);
	const auto held = [&](auto f) { return holding(c, {.ebx = ebx, .edi = edi}, f); };
	const auto has = [&](uint32_t ability) { return held([&] { return ability_of(c, depth, u, ability); }); };
	const auto attack = [&] { return held([&] { return attack_of(c, depth, u); }); };
	const auto attacked = [&] { return (u.status() & has_attacked) && !has(blitz); };
	// Whether its type or its army's has hidden nationality; edi holds
	// army_type's result after it.
	const auto hidden = [&] {
		const int32_t of_army = held([&] { return army_type_of(c, depth, u); });
		edi = static_cast<uint32_t>(of_army);
		return type_or_army_has(c, depth, u, of_army, hidden_nationality);
	};
	const auto peaceful = [&](int32_t other) { return other > 0 && other != owner && !at_war(c, owner, other); };
	const bool land = type_of(c, u.type()).unit_class() == UnitType::land;
	const int32_t holder = at(3);
	if (holder != -1 && holder != owner) {
		if (attack() == 0) return 3;
		if (!land) return 4;
		if (water) {
			if (!has(amphibious) || attack() <= 0) return 5;
			if ((u.status() & has_attacked) && !has(blitz) && !amphibious_attack) return 5;
		}
		const bool city = direct_at<tile::has_city>(c, depth, tile_there(c, depth, map, at(0), at(1)));
		ebx = (ebx & 0xFFFFFF00) | city;
		if (attacked()) {
			if (city || !hidden()) return 8;
		}
		if (!attacked() && city && hidden()) {
			has(hidden_nationality);
			if (peaceful(holder)) return 0x0a;
		}
	}
	const int32_t occupier = at(2);
	if (occupier != -1 && occupier != owner) {
		if (attack() == 0) return 7;
		bool walk = false, done = false;
		if (land && water) {
			if (has(amphibious) && attack() > 0) {
				if (!(u.status() & has_attacked)) done = true;
				else if (!has(blitz)) walk = true;
			} else {
				walk = true;
			}
		}
		if (walk) {
			edi = static_cast<uint32_t>(owner);
			const IdList units = the_unit_list(c);
			const auto next = [&](int32_t slot) {
				return direct_at<tile_units::get>(c, depth, the_tile_units(c), slot, gaddr<int32_t>(flag_slot));
			};
			for (auto slot = static_cast<int32_t>(call_at(c, depth, civ3_tile_first_unit_at,
			                                             {static_cast<uint32_t>(at(0)), static_cast<uint32_t>(at(1)),
			                                              flag_slot}));
			     slot != -1; slot = next(static_cast<int32_t>(rc::rd32(c.mem, flag_slot)))) {
				const Unit v(c, direct_at<id_list::object>(c, depth, units, slot));
				if (v && v.owner() != owner && held([&] { return defence_of(c, depth, v); }) > 0) return 6;
			}
		}
		if (!done && attacked()) return 8;
	}
	switch (direct_at<can_pass_between>(c, depth, u, u.x(), u.y(), at(0), at(1), true)) {
	case 1: return 0x0c;
	case 2: return 0x0d;
	case 3: return 0x0f;
	case 4: return 0x11;
	default: break;
	}
	const int32_t first = at(4);
	ebx = static_cast<uint32_t>(first);
	if (hidden()) return 0;
	return peaceful(first) ? 9 : 0;
}

// The walk of an army's units keeps its next slot in the passenger's
// argument slot. The calls hold in ebx what the original computes
// there: room, counts and army_type's results; in edi Steam's the
// transport, GOG's the passenger.
bool can_load(rc::Cpu& c, Unit t, Unit p) {
	constexpr uint32_t depth = off(0x10, 0xc), walk_depth = 0x10;
	const uint32_t p_slot = c.esp + 4;
	const uint32_t edi = release_is_gog ? p.addr : t.addr;
	uint32_t ebx = c.ebx;
	const auto held = [&](auto f) { return holding(c, {.ebx = ebx, .edi = edi}, f); };
	const auto has = [&](const Unit& u, uint32_t ability) {
		return held([&] { return ability_of(c, depth, u, ability); });
	};
	// The room: Steam's ebx holds the capacity as it asks what is carried,
	// GOG's what is carried as it asks the capacity.
	const auto room_left = [&](uint32_t d) {
		const Room r = room(c, d, t, [&](const Room& so_far, auto call) {
			if constexpr (release_is_gog) ebx = static_cast<uint32_t>(so_far.carried);
			return held(call);
		});
		ebx = release_is_gog ? static_cast<uint32_t>(r.carried) : static_cast<uint32_t>(r.left());
		return r.left();
	};
	if (p.addr == t.addr) return false;
	if (room_left(depth) < 0) return false;
	if (room_left(depth) <= 0) return false;
	if (t.container() != -1) return false;
	const UnitType pt = type_of(c, p.type());
	int32_t carries = pt.capacity();
	if (has(p, army)) {
		const Player owner = player(c, static_cast<uint32_t>(p.owner().get()));
		if (direct_at<players::count_wonders_with_small_flag>(c, depth, owner, carries_one_more, City{c, 0}) > 0)
			carries = static_cast<int32_t>(static_cast<uint32_t>(carries) + 1);
	}
	if (carries != 0) {
		if (!has(p, army) || has(t, army)) return false;
		int32_t left = room_left(walk_depth);
		if (left < 0) left = 0;
		else left = room_left(walk_depth);
		uint32_t n = 0;
		const IdList units = the_unit_list(c);
		for (auto slot = static_cast<int32_t>(call_at(c, walk_depth, civ3_tile_first_unit_at,
		                                             {static_cast<uint32_t>(p.x().get()), static_cast<uint32_t>(p.y().get()),
		                                              p_slot}));
		     slot != -1; slot = direct_at<tile_units::get>(c, walk_depth, the_tile_units(c),
		                                                   static_cast<int32_t>(rc::rd32(c.mem, p_slot)), gaddr<int32_t>(p_slot))) {
			const Unit v(c, direct_at<id_list::object>(c, walk_depth, units, slot));
			if (v && v.container() == p.id())
				n += 1 + static_cast<uint32_t>(method_at(c, walk_depth, civ3_unit_carried_count, v.addr));
		}
		ebx = n + 1;
		if (left < static_cast<int32_t>(ebx)) return false;
	}
	const int32_t p_class = pt.unit_class();
	// army_type's result is in ebx after it.
	const auto type_or_army = [&](const Unit& u, uint32_t ability) {
		const int32_t of_army = held([&] { return army_type_of(c, depth, u); });
		ebx = static_cast<uint32_t>(of_army);
		return type_or_army_has(c, depth, u, of_army, ability);
	};
	const UnitType tt = type_of(c, t.type());
	if (p_class != (type_or_army(t, carries_only_aircraft) ? UnitType::air : UnitType::land)) return false;
	if (has(t, army)) {
		ebx = static_cast<uint32_t>(tt.unit_class());
		if (pt.unit_class() != tt.unit_class()) return false;
	}
	if (has(t, army)) {
		if (held([&] { return attack_of(c, depth, p); }) <= 0) return false;
		if (held([&] { return defence_of(c, depth, p); }) <= 0) return false;
	}
	if (type_or_army(t, carries_only_foot_units)) {
		if (pt.unit_class() != UnitType::land || !has(p, foot_unit)) return false;
	}
	if (type_or_army(t, carries_only_tactical_missiles) && !type_or_army(p, tactical_missile)) return false;
	if (has(p, tactical_missile) && !has(t, carries_only_tactical_missiles)) return false;
	return true;
}

// The frame: the walk's next slot, and below it the free room's text. The
// calls
// hold in ebx the transports found so far, which can_load's room and
// Steam's has_ability save, and in edi x, then where the text's copy ended.
Unit select_transport(rc::Cpu& c, Unit u, int32_t x, int32_t y, bool ask) {
	constexpr uint32_t depth = 0x68;
	const uint32_t next = c.esp - 0x58, number = c.esp - 0x50;
	const int32_t owner = u.owner();
	const auto at_screen = [&] { return Field<int32_t>(c.mem, globals::screen_player) == owner; };
	if (ask && at_screen())
		method_at(c, depth, civ3_popup_set_text_key, globals::popup,
		          {globals::script_path, globals::str_select_transport, 0xFFFFFFFFu, 0, 0x40});
	const Map map = the_map(c);
	if (!direct_at<map::in_bounds>(c, depth, map, x, y)) return {c, 0};
	const Stack s{c, next};
	int32_t slot = s.first(direct_at<map::tile_at>(c, depth, x, y), depth);
	if (slot == -1) return {c, 0};
	const IdList units = the_unit_list(c);
	uint32_t found = 0, edi = static_cast<uint32_t>(x);
	Unit first(c, 0);
	do {
		const Unit v = find_unit(units, slot);
		if (v && v.owner() == owner &&
		    holding(c, {.ebx = found, .edi = edi}, [&] { return direct_at<can_load>(c, depth, v, u); })) {
			++found;
			if (!ask) return v;
			if (found == 1) first = v;
			if (at_screen()) {
				rc::wr8(c.mem, globals::temp_str, 0);
				const UnitType vt = type_of(c, v.type());
				append(c, rc::rd8(c.mem, v.addr + offsetof(Unit::Layout, name))
				              ? v.addr + static_cast<uint32_t>(offsetof(Unit::Layout, name))
				              : vt.addr + static_cast<uint32_t>(offsetof(UnitType::Layout, name)));
				append(c, globals::str_space);
				append(c, globals::str_open_paren);
				const uint32_t labels = rc::rd32(c.mem, globals::text_labels);
				append(c, method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
				                    {rc::rd32(c.mem, labels + off(0x318, 0x314))}));
				edi = append(c, globals::str_space);
				int32_t left = room(c, depth, v, [&](const Room&, auto call) {
					return holding(c, {.ebx = found, .edi = edi}, call);
				}).left();
				if (left >= 0)
					left = room(c, depth, v, [&](const Room&, auto call) {
						return holding(c, {.ebx = found, .edi = edi}, call);
					}).left();
				else
					left = 0;
				call_at(c, depth, civ3__itoa, {static_cast<uint32_t>(left), number, 10});
				append(c, number);
				edi = append(c, globals::str_close_paren);
				method_at(c, depth, civ3_popup_add_choice, globals::popup_choices,
				          {globals::temp_str, static_cast<uint32_t>(v.id().get())});
			}
		}
		slot = s.after();
	} while (slot != -1);
	if (found == 0) return {c, 0};
	if (found == 1 || !at_screen()) return first;
	const auto choice = static_cast<int32_t>(method_at(c, depth, civ3_popup_show, globals::popup, {0, 0}));
	return find_unit(units, choice);
}

// The walk of its tile's units keeps its next slot in x's argument slot. The
// calls hold in ebx Steam's y, GOG's the unit, and in edi Steam's y, then
// the unit carried, and GOG's the caller's, then the unit carried.
bool can_disembark_anything(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x14;
	const uint32_t x_slot = c.esp + 4;
	const Map map = the_map(c);
	if (on_map(map, x, y)) {
		const int32_t of_army = holding(c, {.ebx = u.addr, .edi = release_is_gog ? c.edi : static_cast<uint32_t>(y)},
		                                [&] { return army_type_of(c, depth, u); });
		if (type_or_army_has(c, depth, u, of_army, carries_only_aircraft) &&
		    !direct_at<tile::has_city>(c, depth, tile_there(c, depth, map, x, y)))
			return false;
	}
	if (!direct_at<map::in_bounds>(c, depth, map, u.x(), u.y())) return false;
	const Stack s{c, x_slot};
	const IdList units = the_unit_list(c);
	for (int32_t slot = s.first(tile_there(c, depth, map, u.x(), u.y()), depth); slot != -1; slot = s.after()) {
		const Unit v = find_unit(units, slot);
		if (!v || v.container() != u.id()) continue;
		if (!direct_at<map::in_bounds>(c, depth, map, x, y)) return true;
		if (v.x() == x && v.y() == y) return true;
		const Terrain t = terrain_of(c, terrain_type(c, depth, tile_there(c, depth, map, x, y)));
		if (t.impassable()) continue;
		const uint32_t ebx = release_is_gog ? u.addr : static_cast<uint32_t>(y);
		const auto held = [&](const Holding& h, auto f) { return holding(c, h, f); };
		const Holding at_v{.ebx = ebx, .edi = v.addr};
		if (held(at_v, [&] { return ability_of(c, depth, v, wheeled); }) && t.impassable_by_wheeled()) continue;
		const int32_t used = v.moves_used();
		const Holding moving{.ebx = ebx, .esi = static_cast<uint32_t>(used), .edi = v.addr,
		                     .ebp = static_cast<uint32_t>(x)};
		if (held(moving, [&] { return moves_left(c, depth + 8, v, used); }) <= 0) continue;
		const int32_t holder = direct_at<map::holder_at>(c, depth, x, y, -1, true);
		if (holder == -1 || holder == v.owner()) return true;
		if (!held(at_v, [&] { return ability_of(c, depth, v, amphibious); })) continue;
		if (held(at_v, [&] { return attack_of(c, depth, v); }) <= 0) continue;
		if (!(v.status() & has_attacked)) return true;
		if (held(at_v, [&] { return ability_of(c, depth, v, blitz); })) return true;
	}
	return false;
}

} // namespace civ3::units

CIV3_ADAPTER(unit_can_pass_between, civ3::units::can_pass_between);
CIV3_ADAPTER(unit_can_move_to_adjacent_tile, civ3::units::can_move_to_adjacent_tile);
CIV3_ADAPTER(unit_can_load, civ3::units::can_load);
CIV3_ADAPTER(unit_select_transport, civ3::units::select_transport);
CIV3_ADAPTER(unit_can_disembark_anything, civ3::units::can_disembark_anything);
