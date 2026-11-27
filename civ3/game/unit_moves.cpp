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
#include "civ3/engine/native/text_fields.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/files.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/popup.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"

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
using rc::Cpu;

constexpr int32_t no_type = -1;
// The status bit of a unit that has attacked this turn.
constexpr uint32_t has_attacked = 4;
// The small wonder flag that lets an army carry one more unit.
constexpr uint32_t carries_one_more = 4;
// The moves left are clamped to this.
constexpr int32_t most_moves = 9999;

UnitType type_of(const Cpu& c, int32_t type) {
	return civ3::the_scenario(c).unit_types()[static_cast<uint32_t>(type)];
}
Terrain terrain_of(const Cpu& c, int32_t terrain) {
	return civ3::the_scenario(c).terrains()[static_cast<uint32_t>(terrain)];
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
	return static_cast<uint8_t>(t.is_water_at(c, depth));
}
int32_t terrain_type(Cpu& c, uint32_t depth, const Tile& t) {
	return static_cast<int32_t>(t.terrain_type_at(c, depth));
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
int32_t inlined_moves_left(Cpu& c, uint32_t depth, const Unit& u, int32_t used) {
	const auto v = static_cast<int32_t>(static_cast<uint32_t>(civ3::direct_at<civ3::units::max_move_points>(c, depth, u)) -
	                                    static_cast<uint32_t>(used));
	return v < 0 ? 0 : v > most_moves ? most_moves : v;
}

// The room left on a transport: its capacity less what it carries, asked in
// the original's order.
int32_t room(Cpu& c, uint32_t depth, const Unit& t) {
	const auto has = static_cast<uint32_t>(civ3::direct_at<civ3::units::capacity>(c, depth, t));
	const auto used = static_cast<uint32_t>(civ3::direct_at<civ3::units::carried_count>(c, depth, t));
	return static_cast<int32_t>(has - used);
}

bool at_war(const Cpu& c, int32_t player, int32_t other) {
	// The original indexes the players' at_war from the first player's.
	return civ3::player(c, static_cast<uint32_t>(player)).at_war()[static_cast<uint32_t>(other)] != 0;
}

int32_t plus(int32_t a, uint32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) + b); }

// The game's temporary string, appended to as the original inlines strcat.
void append(Cpu& c, civ3::gaddr<const char> s) {
	civ3::gaddr<uint8_t> end = civ3::temp_str(c).ptr().as<uint8_t>();
	while (civ3::deref(c, end).get()) end += 1;
	civ3::gaddr<const uint8_t> from = s.as<const uint8_t>();
	uint8_t b;
	do {
		b = civ3::deref(c, from).get();
		from += 1;
		civ3::deref(c, end) = b;
		end += 1;
	} while (b);
}

} // namespace

namespace civ3::units {

int32_t capacity(rc::Cpu& c, Unit u) {
	const int32_t of_type = type_of(c, u.type()).capacity();
	if (!ability_of(c, 0, u, UnitType::army)) return of_type;
	const Player p = player(c, static_cast<uint32_t>(u.owner().get()));
	if (direct<players::count_wonders_with_small_flag>(c, p, carries_one_more, City(c, 0)) <= 0) return of_type;
	return plus(type_of(c, u.type()).capacity(), 1);
}

// The walk's next slot is a local 8 below the entry esp, as in the
// original's frame.
int32_t carried_count(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 8;
	const Map map = the_map(c);
	const int32_t x = u.x(), y = u.y();
	if (!direct_at<map::in_bounds>(c, depth, map, x, y)) return 0;
	civ3::storage_t<int32_t> s_storage{};
	const Stack s{c, civ3::local_view<int32_t>(s_storage).ptr()};
	const IdList units = the_unit_list(c);
	int32_t n = 0;
	for (int32_t slot = s.first(tile_there(c, depth, map, x, y), depth); slot != -1; slot = s.after()) {
		const Unit v = find_unit(units, slot);
		if (v && v.container() == u.id()) n = plus(n, static_cast<uint32_t>(direct_at<carried_count>(c, depth, v)) + 1);
	}
	return n;
}

int32_t holders_at(rc::Cpu& c, Unit u, gaddr<TileHolders> out, int32_t x, int32_t y) {
	const TileHolders h = TileHolders(c, out);
	h.x() = x;
	h.y() = y;
	h.occupier() = -1;
	h.owner() = -1;
	h.holder() = -1;
	const Map map = the_map(c);
	if (!on_map(map, x, y)) return 1;
	h.occupier() = direct<map::occupier_at>(c, x, y, u.owner(), false);
	if (direct<tile::has_city>(c, tile_there(c, 0, map, h.x(), h.y()))) {
		h.owner() = direct<map::city_owner_at>(c, h.x(), h.y());
	} else if (static_cast<uint8_t>(tile_there(c, 0, map, h.x(), h.y()).has_building(c))) {
		h.owner() = direct<map::building_owner_at>(c, h.x(), h.y());
	} else {
		const bool camp = static_cast<uint8_t>(tile_there(c, 0, map, h.x(), h.y()).has_camp(c, 0));
		h.owner() = camp ? 0 : -1;
	}
	h.holder() = h.owner() != -1 ? h.owner() : h.occupier();
	return 0;
}

// What unit_holders_at finds of the n-th tile around the unit's, wrapped
// where the map wraps. The offsets go into a local and n's slot.
int32_t holders_toward(rc::Cpu& c, Unit u, int32_t n, gaddr<TileHolders> out) {
	int32_t n_slot_storage = n;
	constexpr uint32_t depth = 0x10;
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(n_slot_storage).ptr();
	const int32_t ux = u.x(), uy = u.y();
	direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
	const Map map = the_map(c);
	const uint32_t wraps = map.wrap_flags() & 0xff;
	const auto wrap = [](int32_t v, int32_t size) { return v < 0 ? plus(v, static_cast<uint32_t>(size)) : v >= size ? plus(v, -static_cast<uint32_t>(size)) : v; };
	int32_t y = plus(civ3::deref(c, dy), static_cast<uint32_t>(uy));
	if (wraps & Map::wraps_y) y = wrap(y, map.height());
	int32_t x = plus(civ3::deref(c, dx), static_cast<uint32_t>(ux));
	if (wraps & Map::wraps_x) x = wrap(x, map.width());
	return direct_at<holders_at>(c, depth, u, out, x, y);
}

bool terrain_impassable(rc::Cpu& c, Unit u, int32_t terrain) {
	const Terrain t = terrain_of(c, terrain);
	if (t.impassable()) return true;
	const int32_t of_army = army_type_of(c, 0, u);
	return type_or_army_has(c, 0, u, of_army, UnitType::wheeled) && t.impassable_by_wheeled();
}

// The original asks army_type again for blitz.
bool can_attack_ashore(rc::Cpu& c, Unit u, bool again) {
	if (!type_or_army_has(c, 0, u, army_type_of(c, 0, u), UnitType::amphibious)) return false;
	if (attack_of(c, 0, u) <= 0) return false;
	if (!(u.status() & has_attacked)) return true;
	if (type_or_army_has(c, 0, u, army_type_of(c, 0, u), UnitType::blitz)) return true;
	return again;
}

// The corners' offsets are the locals at the top of the frame, above `this`
// as in the original's.
int32_t can_pass_between(rc::Cpu& c, Unit u, int32_t x, int32_t y, int32_t to_x, int32_t to_y, bool transport) {
	constexpr uint32_t depth = 8;
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	const int32_t owner = u.owner();
	if (direct_at<map::city_owner_at>(c, depth, to_x, to_y) == owner) return 0;
	const int32_t cls = type_of(c, u.type()).unit_class();
	if (cls == UnitType::air) return 0;
	const Map map = the_map(c);
	if (cls == UnitType::sea) {
		if (is_water(c, depth, tile_there(c, depth, map, x, y)) && is_water(c, depth, tile_there(c, depth, map, to_x, to_y))) {
			const auto n = civ3::direct_at<civ3::map::neighbor_index>(c, depth,
				map, x, y, to_x, to_y, 9);
			if (n == 2 || n == 4 || n == 6 || n == 8) {
				// The two tiles a diagonal step passes between: the
				// neighbours before and after it, n - 2 and n (mod 8).
				const auto corner = [&](int32_t k) {
					direct_at<map::neighbor_offset>(c, depth, k % 8 + 1, dx.ptr(), dy.ptr());
					const int32_t cx = direct_at<map::wrap_x>(c, depth, map, plus(x, static_cast<uint32_t>(dx.get())));
					const int32_t cy = direct_at<map::wrap_y>(c, depth, map, plus(y, static_cast<uint32_t>(dy.get())));
					return std::pair{cx, cy};
				};
				const auto [ax, ay] = corner(n + 6);
				const auto [bx, by] = corner(n);
				const auto water_at = [&](int32_t cx, int32_t cy) {
					return on_map(map, cx, cy) && is_water(c, depth, tile_there(c, depth, map, cx, cy));
				};
				if (!water_at(ax, ay) && !water_at(bx, by)) return 2;
			}
		}
		if (!transport || !direct_at<can_disembark_anything>(c, depth, u, to_x, to_y)) {
			if (!is_water(c, depth, tile_there(c, depth, map, to_x, to_y))) return 2;
		}
		const Terrain t = terrain_of(c, terrain_type(c, depth, tile_there(c, depth, map, to_x, to_y)));
		if (!t.impassable()) {
			if (!ability_of(c, depth, u, UnitType::wheeled) || !t.impassable_by_wheeled()) return 0;
		}
		return 4;
	}
	if (is_water(c, depth, tile_there(c, depth, map, to_x, to_y))) {
		if (!direct_at<select_transport>(c, depth, u, to_x, to_y, false) || !transport) return 3;
	}
	const Terrain t = terrain_of(c, terrain_type(c, depth, tile_there(c, depth, map, to_x, to_y)));
	if (!t.impassable()) {
		const int32_t of_army = army_type_of(c, depth, u);
		if (!type_or_army_has(c, depth, u, of_army, UnitType::wheeled) || !t.impassable_by_wheeled()) return 0;
	}
	const auto road = [&](int32_t tx, int32_t ty) {
		return static_cast<uint8_t>(tile_there(c, depth, map, tx, ty).has_road_at(c, depth, 0));
	};
	if (road(to_x, to_y) && road(x, y)) return 0;
	return 1;
}

// The frame: dx at the bottom and above it what unit_holders_at finds of the
// tile in the direction (its place, the player whose units are there, the
// owner of its city, colony or camp, and the first of those), dy in the
// direction's argument slot, and the walk's next slot in the last argument's.
int32_t can_move_to_adjacent_tile(rc::Cpu& c, Unit u, int32_t direction, bool amphibious_attack) {
	civ3::storage_t<int32_t> flag_slot_storage = static_cast<int32_t>(amphibious_attack);
	int32_t direction_slot_storage = direction;
	constexpr uint32_t depth = 0x18;
	const civ3::Local<int32_t> dir_slot = civ3::local_view<int32_t>(direction_slot_storage);
	const civ3::Local<int32_t> flag_slot = civ3::local_view<int32_t>(flag_slot_storage);
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<TileHolders> found_storage{};
	const TileHolders found = civ3::local_view<TileHolders>(found_storage);
	const Map map = the_map(c);
	const int32_t owner = u.owner();
	direct_at<map::neighbor_offset>(c, depth, direction, dx.ptr(), dir_slot.ptr());
	const int32_t nx = direct_at<map::wrap_x>(c, depth, map, plus(u.x(), static_cast<uint32_t>(dx.get())));
	const int32_t ny = direct_at<map::wrap_y>(c, depth, map, plus(u.y(), static_cast<uint32_t>(dir_slot.get())));
	if (direct_at<holders_at>(c, depth, u, found.ptr(), nx, ny) == 1)
		return 0x10;
	const auto water = static_cast<uint8_t>(direct_at<map::tile_at>(c, depth, u.x(), u.y()).is_water_at(c, depth));
	if (inlined_moves_left(c, depth, u, u.moves_used()) == 0) return 2;
	const auto has = [&](uint32_t ability) { return ability_of(c, depth, u, ability); };
	const auto attack = [&] { return attack_of(c, depth, u); };
	const auto attacked = [&] { return (u.status() & has_attacked) && !has(UnitType::blitz); };
	// Whether its type or its army's has hidden nationality.
	const auto hidden = [&] { return type_or_army_has(c, depth, u, army_type_of(c, depth, u), UnitType::hidden_nationality); };
	const auto peaceful = [&](int32_t other) { return other > 0 && other != owner && !at_war(c, owner, other); };
	const bool land = type_of(c, u.type()).unit_class() == UnitType::land;
	const int32_t holder = found.owner();
	if (holder != -1 && holder != owner) {
		if (attack() == 0) return 3;
		if (!land) return 4;
		if (water) {
			if (!has(UnitType::amphibious) || attack() <= 0) return 5;
			if ((u.status() & has_attacked) && !has(UnitType::blitz) && !amphibious_attack) return 5;
		}
		const bool city = direct_at<tile::has_city>(c, depth, tile_there(c, depth, map, found.x(), found.y()));
		if (attacked()) {
			if (city || !hidden()) return 8;
		}
		if (!attacked() && city && hidden()) {
			has(UnitType::hidden_nationality);
			if (peaceful(holder)) return 0x0a;
		}
	}
	const int32_t occupier = found.occupier();
	if (occupier != -1 && occupier != owner) {
		if (attack() == 0) return 7;
		bool walk = false, done = false;
		if (land && water) {
			if (has(UnitType::amphibious) && attack() > 0) {
				if (!(u.status() & has_attacked)) done = true;
				else if (!has(UnitType::blitz)) walk = true;
			} else {
				walk = true;
			}
		}
		if (walk) {
			const IdList units = the_unit_list(c);
			const auto next = [&](int32_t slot) {
				return direct_at<tile_units::get>(c, depth, the_tile_units(c), slot, flag_slot.ptr().as<int32_t>());
			};
			for (auto slot = civ3::direct_at<civ3::map::first_unit_at>(c, depth, found.x(), found.y(),
				flag_slot.ptr());
			     slot != -1; slot = next(static_cast<int32_t>(flag_slot.get()))) {
				const Unit v{c, (direct_at<id_list::object>(c, depth, units, slot)).as<Unit>()};
				if (v && v.owner() != owner && defence_of(c, depth, v) > 0) return 6;
			}
		}
		if (!done && attacked()) return 8;
	}
	switch (direct_at<can_pass_between>(c, depth, u, u.x(), u.y(), found.x(), found.y(), true)) {
	case 1: return 0x0c;
	case 2: return 0x0d;
	case 3: return 0x0f;
	case 4: return 0x11;
	default: break;
	}
	const int32_t first = found.holder();
	if (hidden()) return 0;
	return peaceful(first) ? 9 : 0;
}

// The frame: what unit_holders_at finds of (x, y), 0x14 below the entry
// esp, and the walk of its units' next slot in y's argument slot.
int32_t can_teleport_to(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	int32_t y_slot_storage = y;
	constexpr uint32_t depth = 0x24;
	civ3::TileHoldersLayout holders{};
	const TileHolders h = civ3::native_view<TileHolders>(c, holders);
	const civ3::Local<int32_t> y_slot = civ3::local_view<int32_t>(y_slot_storage);
	const Map map = the_map(c);
	const int32_t owner = u.owner();
	if (direct_at<holders_at>(c, depth, u, h.ptr(), x, y) == 1) return 0x10;
	const bool water = is_water(c, depth, tile_there(c, depth, map, u.x(), u.y()));
	if (inlined_moves_left(c, depth, u, u.moves_used()) == 0) return 2;
	const auto has = [&](uint32_t ability) { return ability_of(c, depth, u, ability); };
	const auto attack = [&] { return attack_of(c, depth, u); };
	const bool attacked = (u.status() & has_attacked) != 0;
	const bool land = type_of(c, u.type()).unit_class() == UnitType::land;
	if (h.owner() != -1 && h.owner() != owner) {
		if (attack() == 0) return 3;
		if (!land) return 4;
		if (water) {
			if (!has(UnitType::amphibious) || attack() <= 0) return 5;
			if (attacked && !has(UnitType::blitz)) return 5;
		}
		if (attacked && !has(UnitType::blitz)) return 8;
	}
	if (h.occupier() != -1 && h.occupier() != owner) {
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
		if (walk && direct_at<map::in_bounds>(c, depth, map, h.x(), h.y())) {
			const IdList units = the_unit_list(c);
			const Stack s{c, y_slot.ptr()};
			for (int32_t slot = s.first(direct_at<map::tile_at>(c, depth, h.x(), h.y()), depth); slot != -1; slot = s.after()) {
				const Unit v{c, (direct_at<id_list::object>(c, depth, units, slot)).as<Unit>()};
				if (v && v.owner() != owner && defence_of(c, depth, v) > 0) return 6;
			}
		}
		if (!landing && attacked && !type_or_army_has(c, depth, u, army_type_of(c, depth, u), UnitType::blitz)) return 8;
	}
	switch (direct_at<can_pass_between>(c, depth, u, u.x(), u.y(), h.x(), h.y(), true)) {
	case 1: return 0x0c;
	case 2: return 0x0d;
	case 3: return 0x0f;
	case 4: return 0x11;
	default: break;
	}
	if (type_or_army_has(c, depth, u, army_type_of(c, depth, u), UnitType::hidden_nationality)) return 0;
	const int32_t first = h.holder();
	return first > 0 && first != owner && !at_war(c, owner, first) ? 9 : 0;
}

// The walk of an army's units keeps its next slot in the passenger's
// argument slot.
bool can_load(rc::Cpu& c, Unit t, Unit p) {
	civ3::storage_t<int32_t> p_slot_storage{};
	const civ3::Local<int32_t> p_slot = civ3::local_view<int32_t>(p_slot_storage);
	const auto has = [&](const Unit& u, uint32_t ability) { return ability_of(c, 0, u, ability); };
	if (p == t) return false;
	if (room(c, 0, t) < 0) return false;
	if (room(c, 0, t) <= 0) return false;
	if (t.container() != -1) return false;
	const UnitType pt = type_of(c, p.type());
	int32_t carries = pt.capacity();
	if (has(p, UnitType::army)) {
		const Player owner = player(c, static_cast<uint32_t>(p.owner().get()));
		if (direct<players::count_wonders_with_small_flag>(c, owner, carries_one_more, City{c, 0}) > 0)
			carries = static_cast<int32_t>(static_cast<uint32_t>(carries) + 1);
	}
	if (carries != 0) {
		if (!has(p, UnitType::army) || has(t, UnitType::army)) return false;
		int32_t left = room(c, 0, t);
		if (left < 0) left = 0;
		else left = room(c, 0, t);
		uint32_t n = 0;
		const IdList units = the_unit_list(c);
		for (auto slot = civ3::direct<civ3::map::first_unit_at>(c, p.x().get(), p.y().get(),
			p_slot.ptr());
		     slot != -1; slot = direct<tile_units::get>(c, the_tile_units(c), p_slot.get(),
		                                                p_slot.ptr())) {
			const Unit v{c, (direct<id_list::object>(c, units, slot)).as<Unit>()};
			if (v && v.container() == p.id()) n += 1 + static_cast<uint32_t>(direct<carried_count>(c, v));
		}
		if (left < static_cast<int32_t>(n + 1)) return false;
	}
	const int32_t p_class = pt.unit_class();
	const auto type_or_army = [&](const Unit& u, uint32_t ability) {
		return type_or_army_has(c, 0, u, army_type_of(c, 0, u), ability);
	};
	const UnitType tt = type_of(c, t.type());
	if (p_class != (type_or_army(t, UnitType::carries_only_aircraft) ? UnitType::air : UnitType::land)) return false;
	if (has(t, UnitType::army) && pt.unit_class() != tt.unit_class()) return false;
	if (has(t, UnitType::army)) {
		if (attack_of(c, 0, p) <= 0) return false;
		if (defence_of(c, 0, p) <= 0) return false;
	}
	if (type_or_army(t, UnitType::carries_only_foot_units)) {
		if (pt.unit_class() != UnitType::land || !has(p, UnitType::foot_unit)) return false;
	}
	if (type_or_army(t, UnitType::carries_only_tactical_missiles) && !type_or_army(p, UnitType::tactical_missile)) return false;
	if (has(p, UnitType::tactical_missile) && !has(t, UnitType::carries_only_tactical_missiles)) return false;
	return true;
}

// The frame: the walk's next slot, and above it the free room's text.
Unit select_transport(rc::Cpu& c, Unit u, int32_t x, int32_t y, bool ask) {
	constexpr uint32_t depth = 0x58;
	civ3::storage_t<int32_t> next_storage{};
	const civ3::Local<int32_t> next = civ3::local_view<int32_t>(next_storage);
	civ3::storage_t<int32_t> number_storage{};
	const civ3::Local<int32_t> number = civ3::local_view<int32_t>(number_storage);
	const int32_t owner = u.owner();
	const auto at_screen = [&] { return civ3::the_main_screen(c).screen_player() == owner; };
	if (ask && at_screen())
		civ3::direct_at<civ3::ui::popup_set_text_key>(c, depth, civ3::unit_selection_popup(c).popup(),
			civ3::script_path(c).ptr(), ::source_literals::str_select_transport.ptr(),
			static_cast<int32_t>(0xFFFFFFFFu), nullptr, 0x40);
	const Map map = the_map(c);
	if (!direct_at<map::in_bounds>(c, depth, map, x, y)) return {c, 0};
	const Stack s{c, next.ptr()};
	int32_t slot = s.first(direct_at<map::tile_at>(c, depth, x, y), depth);
	if (slot == -1) return {c, 0};
	const IdList units = the_unit_list(c);
	uint32_t found = 0;
	Unit first(c, 0);
	do {
		const Unit v = find_unit(units, slot);
		if (v && v.owner() == owner && direct_at<can_load>(c, depth, v, u)) {
			++found;
			if (!ask) return v;
			if (found == 1) first = v;
			if (at_screen()) {
				civ3::temp_str(c).bytes()[0] = 0;
				const UnitType vt = type_of(c, v.type());
				append(c, v.name().bytes()[0] ? v.name().ptr() : vt.name().ptr());
				append(c, ::civ3::source_literals::str_space.ptr());
				append(c, ::civ3::source_literals::str_open_paren.ptr());

				append(c, civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
					civ3::the_text_buffer(c),
					civ3::text_labels(c)[civ3::labels::space_available / 4].get()));
				append(c, ::civ3::source_literals::str_space.ptr());
				int32_t left = room(c, depth, v);
				left = left >= 0 ? room(c, depth, v) : 0;
				civ3::crt::write_decimal(c, number.ptr().as<char>(), left);
				append(c, number.ptr().as<const char>());
				append(c, ::civ3::source_literals::str_close_paren.ptr());
				civ3::direct_at<civ3::ui::popup_add_choice>(c, depth, civ3::unit_selection_popup(c).popup().choices(), civ3::temp_str(c).ptr(),
					v.id().get());
			}
		}
		slot = s.after();
	} while (slot != -1);
	if (found == 0) return {c, 0};
	if (found == 1 || !at_screen()) return first;
	const auto choice = civ3::direct_at<civ3::ui::popup_show>(c, depth,
		civ3::unit_selection_popup(c).popup(), 0, 0);
	return find_unit(units, choice);
}

// The walk of its tile's units keeps its next slot in x's argument slot.
bool can_disembark_anything(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	int32_t x_slot_storage = x;
	const civ3::Local<int32_t> x_slot = civ3::local_view<int32_t>(x_slot_storage);
	const Map map = the_map(c);
	if (on_map(map, x, y)) {
		if (type_or_army_has(c, 0, u, army_type_of(c, 0, u), UnitType::carries_only_aircraft) &&
		    !direct<tile::has_city>(c, tile_there(c, 0, map, x, y)))
			return false;
	}
	if (!direct<map::in_bounds>(c, map, u.x(), u.y())) return false;
	const Stack s{c, x_slot.ptr()};
	const IdList units = the_unit_list(c);
	for (int32_t slot = s.first(tile_there(c, 0, map, u.x(), u.y()), 0); slot != -1; slot = s.after()) {
		const Unit v = find_unit(units, slot);
		if (!v || v.container() != u.id()) continue;
		if (!direct<map::in_bounds>(c, map, x, y)) return true;
		if (v.x() == x && v.y() == y) return true;
		const Terrain t = terrain_of(c, terrain_type(c, 0, tile_there(c, 0, map, x, y)));
		if (t.impassable()) continue;
		if (ability_of(c, 0, v, UnitType::wheeled) && t.impassable_by_wheeled()) continue;
		if (inlined_moves_left(c, 0, v, v.moves_used()) <= 0) continue;
		const int32_t holder = direct<map::holder_at>(c, x, y, -1, true);
		if (holder == -1 || holder == v.owner()) return true;
		if (!ability_of(c, 0, v, UnitType::amphibious)) continue;
		if (attack_of(c, 0, v) <= 0) continue;
		if (!(v.status() & has_attacked)) return true;
		if (ability_of(c, 0, v, UnitType::blitz)) return true;
	}
	return false;
}

} // namespace civ3::units

CIV3_ADAPTER(unit_can_pass_between, civ3::units::can_pass_between);
CIV3_ADAPTER(unit_can_move_to_adjacent_tile, civ3::units::can_move_to_adjacent_tile);
CIV3_ADAPTER(unit_can_teleport_to, civ3::units::can_teleport_to);
CIV3_ADAPTER(unit_capacity, civ3::units::capacity);
CIV3_ADAPTER(unit_carried_count, civ3::units::carried_count);
CIV3_ADAPTER(unit_holders_at, civ3::units::holders_at);
CIV3_ADAPTER(unit_holders_toward, civ3::units::holders_toward);
CIV3_ADAPTER(unit_terrain_impassable, civ3::units::terrain_impassable);
CIV3_ADAPTER(unit_can_attack_ashore, civ3::units::can_attack_ashore);
CIV3_ADAPTER(unit_can_load, civ3::units::can_load);
CIV3_ADAPTER(unit_select_transport, civ3::units::select_transport);
CIV3_ADAPTER(unit_can_disembark_anything, civ3::units::can_disembark_anything);
