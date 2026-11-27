// What a battle asks of its units (civ3/include/civ3/game/fighter.h,
// civ3/include/civ3/game/unit.h): the defensive bombard's
// round, the unit of an army that fights and a unit's retreat. The
// original asks some queries again (a unit's hit
// points, the screen player's sight of a tile); those are asked once.

#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/path_finder.h"
#include "civ3/game/source_literals.h"
#include "platform/timer.h"
#include "civ3/game/animation_queue.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"

#include <cstdint>


namespace {

using civ3::Unit;
using civ3::biq::UnitType;
using rc::Cpu;

// The status bit of a unit that has bombarded defensively this turn, which
// keeps it from another.
constexpr uint32_t bombarded = 0x40;
constexpr int32_t most_hit_points = 9999;
// The debug bits (Game::debug_bits) that a network game clears, and the one
// that shows everything.
constexpr uint32_t network_cleared = 0x0c, reveal_all = 0x08;
// The path finder's flags of the retreat's check, and the neighbour index's
// ring (map_neighbor_index's last argument) [guess: what they mean].
constexpr uint32_t retreat_search = 0x101, neighbours = 9;

UnitType type_of(const Cpu& c, const Unit& u) {
	return civ3::the_scenario(c).unit_types()[static_cast<uint32_t>(u.type().get())];
}

int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) + static_cast<uint32_t>(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) * static_cast<uint32_t>(b)); }

bool multiplayer(Cpu& c) { return static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c)) != 0; }
bool is_water(Cpu& c, const civ3::Tile& t) { return static_cast<uint8_t>(t.is_water(c)) != 0; }

// A unit's hit points left, from 0 to 9999, and without the clamp.
int32_t hit_points_left(Cpu& c, uint32_t depth, const Unit& u) {
	return plus(civ3::direct_at<civ3::units::max_hit_points>(c, depth, u), -u.damage());
}
int32_t clamped(int32_t hp) { return hp < 0 ? 0 : hp > most_hit_points ? most_hit_points : hp; }

// The tile's index, as the original inlines tile_at's: unchecked.
civ3::Tile tile_there(Cpu& c, int32_t x, int32_t y) {
	const civ3::Map map = civ3::the_map(c);
	const auto index = static_cast<int32_t>((static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) +
	                                         ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF);
	return civ3::direct<civ3::map::tile>(c, map, index);
}

// A unit's strength in the choice of an army's fighter: its attack times its
// hit points (none for a unit below 0), or its defence with the
// fortification bonus of the odds, times its hit points, over 100.
int32_t strength(Cpu& c, uint32_t depth, const Unit& u, bool attacking) {
	const int32_t hp = hit_points_left(c, depth, u);
	if (attacking) return times(civ3::direct_at<civ3::units::attack_strength>(c, depth, u), clamped(hp));
	int32_t fortified = 0;
	const Unit in(c, civ3::direct_at<civ3::id_list::object>(c, depth, civ3::the_unit_list(c), u.container()).as<Unit>());
	if (in && civ3::direct_at<civ3::units::has_ability>(c, depth, in, UnitType::army)) {
		fortified = civ3::direct_at<civ3::units::fortification_bonus>(c, depth,
			in);
	} else if (type_of(c, u).unit_class() == UnitType::land && !is_water(c, civ3::direct_at<civ3::map::tile_at>(c, depth, u.x(), u.y())) &&
	           u.state() == Unit::fortified &&
	           civ3::direct_at<civ3::units::moves_left>(c, depth, u) > 0) {
		fortified = civ3::the_scenario(c).rules().fortification_defence_bonus();
	}
	const int32_t defence = civ3::direct_at<civ3::units::defence_strength>(c, depth, u);
	return times(times(defence, plus(fortified, 100)), clamped(hp)) / 100;
}

// Whether a unit takes the place of the best so far, by the choice of a
// defender's rules (fighter_prefer_defender) or the attacker's.
bool prefers(Cpu& c, uint32_t depth, bool attacking, const Unit& u, int32_t s, const Unit& best, int32_t best_s) {
	if (attacking)
		return civ3::direct_at<civ3::fighter::prefer_attacker>(c, depth, civ3::the_fighter(c), u, s, best, best_s, true);
	return civ3::direct_at<civ3::fighter::prefer_defender>(c, depth, civ3::the_fighter(c), u, s, best, best_s, true);
}

// Whether the screen player sees a place, or the debug bits show
// everything, which a network game clears in the game first.
bool screen_sees(Cpu& c, const Unit& u, int32_t x, int32_t y) {
	const int32_t screen = civ3::the_main_screen(c).screen_player();
	const civ3::Game game = civ3::the_game(c);
	if (multiplayer(c)) game.debug_bits() = game.debug_bits() & ~network_cleared;
	if (game.debug_bits() & reveal_all) return true;
	if (civ3::direct<civ3::players::sees_tile>(c, civ3::player(c, static_cast<uint32_t>(screen)), u.x(), u.y())) return true;
	if (civ3::direct<civ3::units::owner_on_military_map_of>(c, u, screen))
		return true;
	// The first of the tile's bits by its index, unchecked, the others by
	// tile_at, which gives the dummy tile off the map.
	const int32_t now = civ3::the_main_screen(c).screen_player();
	const uint32_t first = tile_there(c, x, y).visible()[0];
	const civ3::Tile t = civ3::direct<civ3::map::tile_at>(c, x, y);
	const uint32_t id = civ3::player(c, static_cast<uint32_t>(now)).id();
	return ((first | t.visible()[1] | t.visible()[2] | t.visible_by_recon()) & 1u << (id & 31)) != 0;
}

} // namespace

namespace civ3::fighter {

void defensive_bombard_damage(rc::Cpu& c, Fighter f, Unit bombarder, Unit attacker) {
	const int32_t chance = direct<odds>(c, f, bombarder, attacker, true, true);
	if (direct<random::draw>(c, the_game(c).random(), 0x400) >= chance) {
		const int32_t damage = plus(attacker.damage(), 1);
		attacker.damage() = damage < 0 ? 0 : damage;
		if (hit_points_left(c, 0, attacker) == 1)
			civ3::direct<civ3::players::count_aggression>(c,
				civ3::player(c, static_cast<uint32_t>(bombarder.owner().get())),
				attacker.owner().get(), 1);
	}
	bombarder.status() = bombarder.status() | bombarded;
}

} // namespace civ3::fighter

namespace civ3::units {

// The army's units are counted with a walk whose slot is a local 0x14 below
// the entry esp, and walked again for the fighter with one 0x24 below it,
// where the original's frame has them; the calls go below them.
Unit army_fighter(rc::Cpu& c, Unit u, int32_t damage, uint32_t attacking) {
	if (!direct<has_ability>(c, u, UnitType::army)) return u;
	civ3::storage_t<int32_t> count_slot_storage{};
	const civ3::Local<int32_t> count_slot = civ3::local_view<int32_t>(count_slot_storage);
	civ3::storage_t<int32_t> walk_slot_storage{};
	const civ3::Local<int32_t> walk_slot = civ3::local_view<int32_t>(walk_slot_storage);
	constexpr uint32_t depth = 0x24;
	const IdList units = the_unit_list(c);

	// Its units, and those they carry.
	int32_t members = 0;
	for (auto slot = civ3::direct_at<civ3::map::first_unit_at>(c, depth, u.x().get(),
		u.y().get(), count_slot.ptr());
	     slot != -1; slot = direct_at<tile_units::get>(c, depth, the_tile_units(c), count_slot.get(),
	                                                   count_slot.ptr())) {
		const Unit v(c, direct_at<id_list::object>(c, depth, units, slot).as<Unit>());
		if (v && v.container() == u.id())
			members = plus(members, plus(civ3::direct_at<civ3::units::carried_count>(c, depth,
				v), 1));
	}

	// Each fighter in turn takes a share of the damage, the first `larger`
	// one more than the others where it does not divide.
	if (members == 0 || (damage == INT32_MIN && members == -1)) divide_error(c, "unit_army_fighter");
	int32_t share = damage / members, larger = members;
	if (times(members, share) < damage) {
		larger = plus(damage, -times(members, share));
		share = plus(share, 1);
	}
	int32_t left = plus(damage, -clamped(hit_points_left(c, depth, u)));
	// The original's result here is the flag it was given, left in eax.
	if (members <= 0) return civ3::Word(attacking).view<Unit>(c);

	const bool attack = static_cast<uint8_t>(attacking) != 0;
	Unit last{c, 0}, best{c, 0};
	int32_t last_strength = 0;
	const units::Stack s{c, walk_slot.ptr()};
	for (int32_t i = 0;;) {
		best = Unit{c, 0};
		int32_t best_strength = 0;
		int32_t slot = direct_at<map::in_bounds>(c, depth, the_map(c), u.x(), u.y())
		                   ? s.first(direct_at<map::tile_at>(c, depth, u.x(), u.y()), depth)
		                   : -1;
		for (; slot != -1; slot = s.after()) {
			const Unit v = find_unit(units, slot);
			if (!v || v.container() != u.id() || v == last) continue;
			const int32_t v_strength = strength(c, depth, v, attack);
			if (last && prefers(c, depth, attack, v, v_strength, last, last_strength)) continue;
			if (prefers(c, depth, attack, v, v_strength, best, best_strength)) {
				best_strength = v_strength;
				best = v;
			}
		}
		const int32_t taken = i < larger ? share : plus(share, -1);
		if (left < taken) return best;
		last = best;
		left = plus(left, -taken);
		last_strength = best_strength;
		if (++i >= members) return best;
	}
}

// The neighbour's offset is in locals 8 and 4 below the entry esp, where the
// original's frame has them.
bool retreat(rc::Cpu& c, Unit u, int32_t direction) {
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	auto d = civ3::direct<civ3::map::neighbor_direction>(c, direction);
	int32_t to_x = -1, to_y = -1, x = 0, y = 0;
	bool found = false;
	// The direction, the next one round and the one before it, by the
	// image's tables, which the original indexes as they are.
	for (int32_t k = 0; k < 3 && !found; ++k) {
		direct_at<map::neighbor_offset>(c, 8, d, dx, dy);
		const int32_t step_x = civ3::deref(c, dx), step_y = civ3::deref(c, dy);
		x = direct<map::wrap_x>(c, the_map(c), plus(u.x(), step_x));
		y = direct<map::wrap_y>(c, the_map(c), plus(u.y(), step_y));
		if (!is_water(c, tile_there(c, x, y)) &&
		    !static_cast<uint8_t>(tile_there(c, x, y).has_goody_hut(c, 0)) &&
		    direct<can_pass_between>(c, u, u.x(), u.y(), x, y, false) == 0) {
			const int32_t holder = direct<map::holder_at>(c, x, y, -1, true);
			if (holder == -1 || holder == u.owner()) {
				const auto path = civ3::direct<civ3::path_finder::find>(c,
					civ3::the_path_finder(c), retreat_search, x, y, u.owner().get(), u.id().get(),
					1, 2, 0, false);
				if (path < 0) {
					found = true;
					break;
				}
				if (to_x == -1) {
					to_x = x;
					to_y = y;
				}
			}
		}
		const uint32_t i = static_cast<uint32_t>(d) * 4;
		d = k == 0 ? ::civ3::source_literals::direction_next.get()[i / 4]
		    : k == 1 ? ::civ3::source_literals::direction_previous.get()[static_cast<uint32_t>(::civ3::source_literals::direction_previous.get()[i / 4])]
		             : d;
	}
	if (!found) {
		if (to_x < 0) return false;
		x = to_x;
		y = to_y;
	}

	if (screen_sees(c, u, x, y)) {
		u.animation().queued_kind() = Animation::idle;
		if (direct<has_ability>(c, u, UnitType::army))
			if (const Unit top = find_unit(the_unit_list(c), u.army_top_defender()))
				top.animation().queued_kind() = Animation::idle;
		const int32_t from_x = u.x(), from_y = u.y();
		const auto step = [&]() {
			return civ3::direct<civ3::map::neighbor_index>(c, civ3::the_map(c),
				from_x, from_y, x, y, static_cast<int32_t>(neighbours));
		};
		const uint8_t facing = u.animation().holds_art();
		if (multiplayer(c)) {
			const uint32_t now = platform::timer::milliseconds(c);
			mp::queue_move(c, u.id(), from_x, from_y, step(), facing, now);
		} else {
			direct<units::animate_move>(c, u, from_x, from_y, step(), facing != 0, false);
		}
	}
	civ3::direct<civ3::units::set_state>(c, u, 0);
	civ3::direct<civ3::units::move>(c, u, x, y);
	return true;
}

} // namespace civ3::units

CIV3_ADAPTER(fighter_defensive_bombard_damage, civ3::fighter::defensive_bombard_damage);
CIV3_ADAPTER(unit_army_fighter, civ3::units::army_fighter);
CIV3_ADAPTER(unit_retreat, civ3::units::retreat);
