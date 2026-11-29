// Defensive bombardment, army fighter selection, and unit retreat.

#include "civ3/guest/bytes.h"
#include "civ3/game/interface.h"
#include "civ3/guest/frame.h"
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
#include "civ3/game/clamp.h"
#include "civ3/game/state.h"

#include <cstdint>

namespace {

using civ3::Unit;
using civ3::biq::UnitType;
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

// A unit's hit points left, from 0 to 9999, and without the clamp.
int32_t hit_points_left(const Unit& u) {
	return civ3::units::max_hit_points(u) - u.damage();
}

// The tile's index, as the original inlines tile_at's: unchecked.

// A unit's strength in the choice of an army's fighter: its attack times its
// hit points (none for a unit below 0), or its defence with the
// fortification bonus of the odds, times its hit points, over 100.
int32_t strength(const Unit& u, bool attacking) {
	const int32_t hp = hit_points_left(u);
	if (attacking) return civ3::units::attack_strength(u) * civ3::clamp_int(hp, 0, most_hit_points);
	int32_t fortified = 0;
	const Unit in(civ3::id_list::object(civ3::the_unit_list(), u.container()).as<Unit>());
	if (in && civ3::units::has_ability(in, UnitType::army)) {
		fortified = civ3::units::fortification_bonus(in);
	} else if (civ3::scenario::unit_type(u.type()).unit_class() == UnitType::land && !(civ3::map::tile_at(u.x(), u.y()).is_water() != 0) &&
	           u.state() == Unit::fortified &&
	           civ3::units::moves_left(u) > 0) {
		fortified = civ3::the_scenario().rules().fortification_defence_bonus();
	}
	const int32_t defence = civ3::units::defence_strength(u);
	return (defence * (fortified + 100) * civ3::clamp_int(hp, 0, most_hit_points)) / 100;
}

// Whether a unit takes the place of the best so far, by the choice of a
// defender's rules (fighter_prefer_defender) or the attacker's.
bool prefers(bool attacking, const Unit& u, int32_t s, const Unit& best, int32_t best_s) {
	if (attacking)
		return civ3::fighter::prefer_attacker(civ3::the_fighter(), u, s, best, best_s, true);
	return civ3::fighter::prefer_defender(civ3::the_fighter(), u, s, best, best_s, true);
}

// Whether the screen player sees a place, or the debug bits show
// everything, which a network game clears in the game first.
bool screen_sees(const Unit& u, int32_t x, int32_t y) {
	const int32_t screen = civ3::game::the_interface().screen_player();
	const civ3::Game game = civ3::the_game();
	if (civ3::net::is_multiplayer()) game.debug_bits() = game.debug_bits() & ~network_cleared;
	if (game.debug_bits() & reveal_all) return true;
	if (civ3::players::sees_tile(civ3::player(static_cast<uint32_t>(screen)), u.x(), u.y())) return true;
	if (civ3::units::owner_on_military_map_of(u, screen))
		return true;
	// The first of the tile's bits by its index, unchecked, the others by
	// tile_at, which gives the dummy tile off the map.
	const int32_t now = civ3::game::the_interface().screen_player();
	const uint32_t first = civ3::map::tile_at(x, y).visible()[0];
	const civ3::Tile t = civ3::map::tile_at(x, y);
	const uint32_t id = civ3::player(static_cast<uint32_t>(now)).id();
	return ((first | t.visible()[1] | t.visible()[2] | t.visible_by_recon()) & 1u << (id & 31)) != 0;
}

} // namespace

namespace civ3::fighter {

void defensive_bombard_damage(Fighter f, Unit bombarder, Unit attacker) {
	const int32_t chance = odds(f, bombarder, attacker, true, true);
	if (random::draw(the_game().random(), 0x400) >= chance) {
		const int32_t damage = attacker.damage() + 1;
		attacker.damage() = damage < 0 ? 0 : damage;
		if (hit_points_left(attacker) == 1)
			civ3::players::count_aggression(civ3::player(static_cast<uint32_t>(bombarder.owner().get())), attacker.owner().get(), 1);
	}
	bombarder.status() = bombarder.status() | bombarded;
}

} // namespace civ3::fighter

namespace civ3::units {

Unit army_fighter(Unit u, int32_t damage, uint32_t attacking) {
	if (!has_ability(u, UnitType::army)) return u;
	civ3::storage_t<int32_t> count_slot_storage{};
	const civ3::Local<int32_t> count_slot = civ3::local_view<int32_t>(count_slot_storage);
	civ3::storage_t<int32_t> walk_slot_storage{};
	const civ3::Local<int32_t> walk_slot = civ3::local_view<int32_t>(walk_slot_storage);
	const IdList units = the_unit_list();

	// Its units, and those they carry.
	int32_t members = 0;
	for (auto slot = civ3::map::first_unit_at(u.x().get(), u.y().get(), count_slot.ptr());
	     slot != -1; slot = tile_units::get(the_tile_units(), count_slot.get(), count_slot.ptr())) {
		const Unit v(id_list::object(units, slot).as<Unit>());
		if (v && v.container() == u.id())
			members = members + civ3::units::carried_count(v) + 1;
	}

	// Each fighter in turn takes a share of the damage, the first `larger`
	// one more than the others where it does not divide.
	if (members == 0 || (damage == INT32_MIN && members == -1)) divide_error("unit_army_fighter");
	int32_t share = damage / members, larger = members;
	if (members * share < damage) {
		larger = damage - members * share;
		share = share + 1;
	}
	int32_t left = damage - civ3::clamp_int(hit_points_left(u), 0, most_hit_points);
	// The original's result here is the flag it was given, left in eax.
	if (members <= 0) return civ3::Word(attacking).view<Unit>();

	const bool attack = static_cast<uint8_t>(attacking) != 0;
	Unit last{0}, best{0};
	int32_t last_strength = 0;
	const units::Stack s{walk_slot.ptr()};
	for (int32_t i = 0;;) {
		best = Unit{0};
		int32_t best_strength = 0;
		int32_t slot = map::in_bounds(the_map(), u.x(), u.y())
		                   ? s.first(map::tile_at(u.x(), u.y()))
		                   : -1;
		for (; slot != -1; slot = s.after()) {
			const Unit v = find_unit(units, slot);
			if (!v || v.container() != u.id() || v == last) continue;
			const int32_t v_strength = strength(v, attack);
			if (last && prefers(attack, v, v_strength, last, last_strength)) continue;
			if (prefers(attack, v, v_strength, best, best_strength)) {
				best_strength = v_strength;
				best = v;
			}
		}
		const int32_t taken = i < larger ? share : share - 1;
		if (left < taken) return best;
		last = best;
		left = left - taken;
		last_strength = best_strength;
		if (++i >= members) return best;
	}
}

bool retreat(Unit u, int32_t direction) {
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	auto d = civ3::map::neighbor_direction(direction);
	int32_t to_x = -1, to_y = -1, x = 0, y = 0;
	bool found = false;
	// The direction, the next one round and the one before it, by the
	// image's tables, which the original indexes as they are.
	for (int32_t k = 0; k < 3 && !found; ++k) {
		map::neighbor_offset(d, dx, dy);
		const int32_t step_x = civ3::deref(dx), step_y = civ3::deref(dy);
		x = map::wrap_x(the_map(), u.x() + step_x);
		y = map::wrap_y(the_map(), u.y() + step_y);
		if (!(civ3::map::tile_at(x, y).is_water() != 0) &&
		    !static_cast<uint8_t>(civ3::map::tile_at(x, y).has_goody_hut(0)) &&
		    can_pass_between(u, u.x(), u.y(), x, y, false) == 0) {
			const int32_t holder = map::holder_at(x, y, -1, true);
			if (holder == -1 || holder == u.owner()) {
				const auto path = civ3::path_finder::find(civ3::the_path_finder(), retreat_search, x, y, u.owner().get(), u.id().get(), 1, 2, 0, false);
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

	if (screen_sees(u, x, y)) {
		u.animation().queued_kind() = Animation::idle;
		if (has_ability(u, UnitType::army))
			if (const Unit top = find_unit(the_unit_list(), u.army_top_defender()))
				top.animation().queued_kind() = Animation::idle;
		const int32_t from_x = u.x(), from_y = u.y();
		const auto step = [&]() {
			return civ3::map::neighbor_index(civ3::the_map(), from_x, from_y, x, y, static_cast<int32_t>(neighbours));
		};
		const uint8_t facing = u.animation().holds_art();
		if (civ3::net::is_multiplayer()) {
			const uint32_t now = platform::timer::milliseconds();
			mp::queue_move(u.id(), from_x, from_y, step(), facing, now);
		} else {
			units::animate_move(u, from_x, from_y, step(), facing != 0, false);
		}
	}
	civ3::units::set_state(u, 0);
	civ3::units::move(u, x, y);
	return true;
}

} // namespace civ3::units

