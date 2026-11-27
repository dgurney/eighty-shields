// The unit vtable's small slots (civ3/include/civ3/game/unit.h, Unit::Slot):
// its sea, whether a player or a unit is its enemy, its AI's upgrade, the
// target of its type's strategy, whether an escorter is with it, its orders'
// clearing, and its AI's values of a target unit, of a telepad's site and of
// a tile.
//
// Where the original passes the address of a local (the walks' next slots,
// neighbor_offset's offsets), it stays where the original has it, and the
// calls are below it.

#include "civ3/guest/frame.h"
#include "civ3/game/scenario.h"
#include "civ3/game/city.h"
#include "civ3/guest/override.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/ai.h"
#include "civ3/game/attitude.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"

namespace {
namespace source_literals {

CIV3_LITERAL(double_1_1, double, 0x1.199999999999ap+0);
CIV3_LITERAL(double_1_2, double, 0x1.3333333333333p+0);
CIV3_LITERAL(double_1_25, double, 0x1.4000000000000p+0);
CIV3_LITERAL(double_1_5, double, 0x1.8000000000000p+0);

} // namespace source_literals
} // namespace


namespace {

using civ3::Map;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::UnitType;
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }

UnitType type_of(const Cpu& c, int32_t t) { return civ3::the_scenario(c).unit_types()[u32(t)]; }
Unit unit(const Cpu& c, int32_t id) { return civ3::find_unit(civ3::the_unit_list(c), id); }

// The tile's index, as the original inlines tile_at's: unchecked.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, tile_index(map, x, y));
}
int32_t territory(Cpu& c, uint32_t depth, const Tile& t) {
	return static_cast<uint8_t>(t.get_territory_at(c, depth));
}
// The owner's war with another, as the original indexes it from the first
// player's.
bool at_war(const Cpu& c, int32_t player, int32_t other) {
	return civ3::player(c, u32(player)).at_war()[u32(other)] != 0;
}
// A coordinate plus an offset, wrapped once where the map wraps that way, as
// the original inlines map_wrap_x and map_wrap_y.
int32_t wrapped(int32_t v, int32_t size, bool wraps) {
	if (!wraps) return v;
	return v < 0 ? plus(v, size) : v >= size ? plus(v, -size) : v;
}

// The special actions of a telepad and of a teleport (C3X's telepad
// flags), and three of their word's others that a target's value counts.
constexpr uint32_t telepad = 0x10004000, teleports = 0x10008000;
// The upgrade's command, and the AI strategy that upgrades a leader-like
// unit anyway, and the one whose type sets a target.
constexpr uint32_t upgrade_command = 0x10000100, strategy_upgrades = 1u << 1, strategy_targets = 1u << 13;
// The status bits that clearing the orders drops.
constexpr uint32_t cleared_status = 0x180;

} // namespace

namespace civ3::units {

int32_t adjacent_sea(rc::Cpu& c, Unit u) {
	if (const City city = direct<map::city_at>(c, u.x(), u.y()))
		return civ3::direct<civ3::cities::largest_adjacent_sea>(c, city);
	const Tile t = tile_there(c, 0, u.x(), u.y());
	if (!static_cast<uint8_t>(t.is_water(c))) return -1;
	return static_cast<int16_t>(tile_there(c, 0, u.x(), u.y()).get_landmass(c));
}

// With `by_contact`, the owner's war or its contact's bit 5 with the player;
// else its war. A unit of hidden nationality is also the enemy of a player
// its owner's mood is not 0 toward.
bool is_enemy_of_player(rc::Cpu& c, Unit u, int32_t player, bool by_contact) {
	const Player owner = civ3::player(c, u32(u.owner()));
	if (by_contact) {
		if (owner.at_war()[u32(player)] || (owner.contact()[u32(player)] & 0x20)) return true;
	} else if (at_war(c, u.owner(), player)) {
		return true;
	}
	if (!direct<has_ability>(c, u, UnitType::hidden_nationality) || u.owner() == player) return false;
	return direct<players::mood_toward>(c, civ3::player(c, u32(u.owner())), player, 0) != 0;
}

// Through the vtable's is_enemy_of_player: of the barbarians (0) for a unit
// of hidden nationality of another player, else of its owner.
bool is_enemy_of_unit(rc::Cpu& c, Unit u, Unit other, bool by_contact) {
	const int32_t owner = u.owner();
	const bool hidden = direct<has_ability>(c, other, UnitType::hidden_nationality);
	const int32_t player = hidden && owner != -1 && owner != 0 && owner != other.owner() ? 0 : other.owner().get();
	return u.is_enemy_of_player(c, player, by_contact);
}

// A unit that starts a golden age upgrades only of the strategy that lets
// it, or once its owner's golden age has been.
void ai_upgrade(rc::Cpu& c, Unit u) {
	if (!direct<can_perform_command>(c, u, upgrade_command)) return;
	if (direct<has_ability>(c, u, UnitType::starts_golden_age) && !(type_of(c, u.type()).ai_strategies() & strategy_upgrades) &&
	    civ3::player(c, u32(u.owner())).golden_age_end() == -1)
		return;
	direct<upgrade>(c, u, false);
}

void set_target(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	if (!(type_of(c, u.type()).ai_strategies() & strategy_targets)) return;
	if (!direct<site_unclaimed>(c, u, x, y)) return;
	u.target_x() = x;
	u.target_y() = y;
}

// The escorters' cursor is a local 4 below the entry esp.
bool escorter_here(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 4;
	civ3::storage_t<int32_t> cursor_storage{};
	const civ3::Local<int32_t> cursor = civ3::local_view<int32_t>(cursor_storage);
	for (auto id = civ3::direct_at<civ3::units::next_escorter>(c, depth, u,
		cursor.ptr(), true); id != -1;
	     id = civ3::direct_at<civ3::units::next_escorter>(c, depth, u,
			cursor.ptr(), false)) {
		const Unit v = unit(c, id);
		if (v && v.x() == u.x() && v.y() == u.y()) return true;
	}
	return false;
}

void clear_orders(rc::Cpu& c, Unit u) {
	direct<set_state>(c, u, Unit::no_orders);
	const bool grouped = u.group_move();
	u.automated() = 0;
	u.status() &= ~cleared_status;
	if (grouped) direct<leave_group>(c, u);
	u.target_x() = -1;
	u.target_y() = -1;
	u.ai_city() = -1;
	direct<set_escortee>(c, u, -1);
}

// Of a target that it cannot outfight, 1; else its cost in fifties of
// shields, one for a transport and one, with 1.2, 1.5 or 1.25 times the
// target's attack and 1.1 times its defence added for some of its special
// actions, rounded down each step by _ftol, and three more for a telepad.
int32_t ai_target_value(rc::Cpu& c, Unit u, Unit target) {
	const UnitType t = type_of(c, target.type());
	const int32_t defence = t.defence();
	const int32_t value = plus(plus(t.shield_cost() / 50, t.capacity() > 0 ? 1 : 0), 1);
	if (type_of(c, u.type()).attack() < defence) return 1;
	const uint32_t actions = t.actions()[UnitType::special_actions];
	int32_t v = value;
	const auto add = [&](int32_t base, double factor) {
		v = civ3::ftol(static_cast<double>(base) * factor + static_cast<double>(v));
	};
	if (actions & 0x10020000) add(t.attack(), ::source_literals::double_1_2.get());
	if (actions & 0x10040000) add(t.attack(), ::source_literals::double_1_5.get());
	if (actions & 0x10010000) add(t.attack(), ::source_literals::double_1_25.get());
	if (actions & teleports) add(defence, ::source_literals::double_1_1.get());
	if (actions & telepad) v = plus(v, 3);
	return v;
}

// A telepad's site for its AI where its type is a telepad (the closer, the
// more, 1000 over a fifth of the distance and one) or teleports (0), that
// its AI may drop at (by sea for a sea unit) and no one else holds, with a
// point more for each neighbour no enemy is on. The original tests the
// place itself, not the neighbour, against the map's bounds. Its frame
// gives neighbor_offset the slot of `x` for dx and a local 8 below the
// entry esp for dy; the site's city, or 0 for a unit's site
// (find_teleport_target), picks between two copies of the same loop.
int32_t ai_site_value(rc::Cpu& c, Unit u, int32_t x, int32_t y, uint32_t) {
	int32_t x_slot_storage = x;
	constexpr uint32_t depth = 8;
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(x_slot_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	direct_at<map::tile_at>(c, depth, x, y).get_landmass_at(c, depth);
	const bool land = type_of(c, u.type()).unit_class() == UnitType::land;
	if (!civ3::direct_at<civ3::units::ai_can_drop_at>(c, depth, u, x, y,
		static_cast<bool>(land)))
		return 0;
	const int32_t holder = direct_at<map::holder_at>(c, depth, x, y, u.owner(), true);
	if (holder != -1 && holder != u.owner()) return 0;
	const Map map = the_map(c);
	const int32_t d = direct_at<map::distance>(c, depth, map, x, y, u.x(), u.y());
	const uint32_t actions = type_of(c, u.type()).actions()[UnitType::special_actions];
	int32_t value;
	if (actions & telepad) value = actions & teleports ? 0 : 1000 / (d / 5 + 1);
	else if (actions & teleports) value = 0;
	else return 0;
	for (int32_t k = 1; k < 9; ++k) {
		direct_at<map::neighbor_offset>(c, depth, k, dx.ptr(), dy.ptr());
		const int32_t nx = wrapped(plus(dx.get(), x), map.width(),
		                           map.wrap_flags() & Map::wraps_x);
		const int32_t ny = wrapped(plus(dy.get(), y), map.height(),
		                           map.wrap_flags() & Map::wraps_y);
		if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
		if (direct_at<map::combat_occupier_at>(c, depth, nx, ny, u.owner(), true) == -1) value = plus(value, 1);
	}
	return value;
}

// From the vtable's site value: nothing in another player's territory but an
// enemy's, nor with another player's unit there, half for each telepad of
// its own there; then two for each of the 24 tiles around in another's
// territory and four more for an enemy's. The walk's next slot is a local
// 0x10 below the entry esp, dx and dy 8 and 4 below it.
int32_t ai_tile_value(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x10;
	civ3::storage_t<int32_t> next_storage{};
	const civ3::Local<int32_t> next = civ3::local_view<int32_t>(next_storage);
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	auto value = static_cast<int32_t>(u.ai_site_value(c, x, y, civ3::City::none(c)));
	const Map map = the_map(c);
	const Tile here = tile_there(c, depth, x, y);
	if (territory(c, depth, here) != u.owner() && !at_war(c, u.owner(), territory(c, depth, here))) return 0;
	if (direct_at<map::in_bounds>(c, depth, map, x, y)) {
		const Stack s{c, next.ptr()};
		for (int32_t slot = s.first(tile_there(c, depth, x, y), depth); slot != -1; slot = s.after()) {
			const Unit v = unit(c, slot);
			if (!v || v == u) continue;
			if (v.owner() != u.owner()) return 0;
			if (type_of(c, v.type()).actions()[UnitType::special_actions] & telepad) value /= 2;
		}
	}
	for (int32_t k = 1; k < 25; ++k) {
		direct_at<map::neighbor_offset>(c, depth, k, dx.ptr(), dy.ptr());
		const int32_t nx = direct_at<map::wrap_x>(c, depth, map, plus(dx.get(), x));
		const int32_t ny = wrapped(plus(dy.get(), y), map.height(),
		                           map.wrap_flags() & Map::wraps_y);
		if (nx < 0 || nx >= map.width() || ny < 0 || ny >= map.height()) continue;
		const Tile t = tile_there(c, depth, nx, ny);
		if (territory(c, depth, t) != u.owner()) value = plus(value, 2);
		if (at_war(c, u.owner(), territory(c, depth, t))) value = plus(value, 4);
	}
	return value;
}

} // namespace civ3::units

CIV3_ADAPTER(unit_adjacent_sea, civ3::units::adjacent_sea);
CIV3_ADAPTER(unit_is_enemy_of_player, civ3::units::is_enemy_of_player);
CIV3_ADAPTER(unit_is_enemy_of_unit, civ3::units::is_enemy_of_unit);
CIV3_ADAPTER(unit_ai_upgrade, civ3::units::ai_upgrade);
CIV3_ADAPTER(unit_set_target, civ3::units::set_target);
CIV3_ADAPTER(unit_escorter_here, civ3::units::escorter_here);
CIV3_ADAPTER(unit_clear_orders, civ3::units::clear_orders);
CIV3_ADAPTER(unit_ai_target_value, civ3::units::ai_target_value);
CIV3_ADAPTER(unit_ai_site_value, civ3::units::ai_site_value);
CIV3_ADAPTER(unit_ai_tile_value, civ3::units::ai_tile_value);
