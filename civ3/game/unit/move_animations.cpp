// The animations of a unit's move to the next tile: a step that the
// animator plays, and a battle's slide, timed against the clock.

#include "civ3/game/unit_state.h"
#include "civ3/game/interface.h"
#include "civ3/guest/frame.h"
#include "civ3/game/map_queries.h"
#include "civ3/engine/window.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/net/multiplayer.h"
#include "civ3/guest/override.h"
#include "civ3/net/poll.h"
#include "civ3/engine/animation.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "platform/input.h"
#include "platform/timer.h"
#include "civ3/game/state.h"

namespace civ3::units {

namespace {

// The map's pixels of a tile's x and y, before the animation's setters
// add half a tile: the original's signed division of the shifted value.
int32_t pixel_x(int32_t x) { return static_cast<int32_t>(static_cast<uint32_t>(x) << 7) / 2; }
int32_t pixel_y(int32_t y) { return static_cast<int32_t>(static_cast<uint32_t>(y) << 6) / 2; }


void position(Animation a, int32_t x, int32_t y) {
	civ3::engine::animation_set_position(a, x, y);
}

int32_t facing(int32_t dx, int32_t dy) {
	return civ3::map::direction(dx, dy);
}

bool is_army(Unit u) {
	const biq::UnitType type = civ3::the_scenario().unit_types()[u.type()];
	return biq::unit_type::has_ability(type, biq::UnitType::army);
}

// Its animator's list of the units whose moves it animates: in it, the
// unit's `moving` set.
void start_moving(Unit u) {
	if (!u.moving()) civ3::game::the_interface().add_moving(u);
	u.moving() = 1;
}
void stop_moving(Unit u) {
	if (u.moving()) civ3::game::the_interface().drop_moving(u);
	u.moving() = 0;
}

// The kind an animation queues: animation 4's folded setter of its dword at
// 8 (method_set_dword_at_8, 0x00403cc0), on its summary.
constexpr int32_t walk = 1, army_walk = 2;

// The virtual keys of Caps Lock and Shift.
constexpr platform::input::Key vk_capital = platform::input::Key::capital, vk_shift = platform::input::Key::shift;

} // namespace

// A battle's slide (0x005babb0) to the tile (x, y) in `steps` steps of the
// map's pixels over `ms` milliseconds (a tenth of that where Shift is held
// against Caps Lock): the unit among the animator's moving units, facing
// (x, y), put at each step but the last (an army's top defender with it),
// which the animator shows only while the clock is before the step's time,
// its share of `ms`; so the slide never waits, and lasts as
// long as its shown steps take to present. Then the unit is put at (x, y)
// and the animator run once.
void animate_battle_move(Unit u, int32_t x, int32_t y, int32_t steps, int32_t ms) {
	const int32_t from_x = pixel_x(u.x()), from_y = pixel_y(u.y());
	const int32_t to_x = pixel_x(x), to_y = pixel_y(y);
	const int32_t dx = to_x - from_x, dy = to_y - from_y;
	const bool caps = platform::input::is_key_toggled(vk_capital);
	const bool shift = platform::input::is_key_down(vk_shift);
	if (shift != caps) ms /= 10;
	const int64_t frequency = platform::timer::frequency();
	start_moving(u);
	const Animation a = u.animation();
	a.queued_kind() = walk;
	a.direction() = facing(x - u.x(), y - u.y());
	const int64_t start = platform::timer::counter();
	if (steps > 1) {
		const IdList units = the_unit_list();
		const int32_t step_x = dx / steps, step_y = dy / steps;
		int32_t px = step_x + from_x, py = step_y + from_y, due = ms;
		for (int32_t left = steps - 1; left != 0; --left) {
			const int64_t now = platform::timer::counter();
			position(a, px, py);
			animations::set_target(a, px, py);
			if (is_army(u) && u.army_top_defender() != -1) {
				// The original takes the defender's animation at 0x27c of
				// whatever the list gives, a null defender's too.
				position(Unit(units.object(u.army_top_defender()).as<Unit>()).animation(), px, py);
				animations::set_target(Unit(units.object(u.army_top_defender()).as<Unit>()).animation(), px, py);
			}

			const auto ticks = static_cast<uint64_t>(now) - static_cast<uint64_t>(start);
			const int64_t elapsed = alldiv(static_cast<int64_t>(ticks * 1000u), frequency);
			if (elapsed < static_cast<int64_t>(due / steps)) civ3::game::the_interface().update_animations();
			px += step_x;
			py += step_y;
			due += ms;
		}
	}
	stop_moving(u);
	position(a, to_x, to_y);
	animations::set_target(a, to_x, to_y);
	civ3::game::the_interface().set_animating(true);
	civ3::game::the_interface().run_animations();
	civ3::game::the_interface().set_animating(false);
}

// A step's animation (0x005bae60) from (x, y) toward the tile in
// `direction` (one of 9 and up taken as neighbor_direction's), nothing for
// a unit that moves with escorters that has some: the battle's slide in 9
// steps over 100 or (fast) 50 milliseconds, or with `follow` the animator
// played until no unit moves (at most 200 times in a network game, where
// each turn of it also pumps the input and polls the network), facing the
// tile, an army's top defender with it. Across the map's seam, where the
// step is more than two tiles the other way, the unit goes to the tile
// beyond the edge and is put at the real one after.
void animate_move(Unit u, int32_t x, int32_t y, int32_t direction, uint8_t follow, uint8_t fast) {
	// The neighbour's offsets, where the original's frame has them, as their
	// addresses are passed on.
	civ3::storage_t<int32_t> offset_x_storage{};
	const civ3::Local<int32_t> offset_x = civ3::local_view<int32_t>(offset_x_storage);
	civ3::storage_t<int32_t> offset_y_storage{};
	const civ3::Local<int32_t> offset_y = civ3::local_view<int32_t>(offset_y_storage);
	if (u.group_move() && escorters_any(u.escorters())) return;
	if (direction >= 9) direction = map::neighbor_direction(direction);
	map::neighbor_offset(direction, offset_x.ptr(), offset_y.ptr());
	const Map map = the_map();
	int32_t to_x = map::wrap_x(map, offset_x + x);
	int32_t to_y = map::wrap_y(map, offset_y + y);
	// Where it would land across the seam, and that it would.
	int32_t real_x = 0, real_y = 0;
	bool x_wrap = false, y_wrap = false;
	const int32_t width = map.width(), half_width = width / 2;
	if (to_x >= half_width ? x < half_width && to_x - x > 2 : x >= half_width && x - to_x > 2) {
		real_x = to_x;
		to_x = to_x >= half_width ? to_x - width : to_x + width;
		x_wrap = true;
	}
	const int32_t height = map.height(), half_height = height / 2;
	if (to_y >= half_height ? y < half_height && to_y - y > 2 : y >= half_height && y - to_y > 2) {
		real_y = to_y;
		to_y = to_y >= half_height ? to_y - height : to_y + height;
		y_wrap = true;
	}
	const IdList units = the_unit_list();
	const Animation a = u.animation();
	if (!follow) {
		animate_battle_move(u, to_x, to_y, 9, fast ? 50 : 100);
	} else {
		start_moving(u);
		const int32_t px = pixel_x(to_x), py = pixel_y(to_y);
		animations::set_target(a, px, py);
		const int32_t dx = to_x - x, dy = to_y - y;
		a.direction() = facing(dx, dy);
		if (is_army(u)) {
			if (const Unit top = Unit(units.object(u.army_top_defender()).as<Unit>())) {
				animations::set_target(top.animation(), px, py);
				top.animation().direction() = facing(dx, dy);
				top.animation().queued_kind() = army_walk;
			}
		}
		for (int32_t turns = 0; civ3::game::the_interface().moving_count() > 0;) {
			if (civ3::net::is_multiplayer() && turns >= 200) break;
			++turns;
			civ3::game::the_interface().collect_units();
			const Unit holder(a.object().get().as<Unit>());
			if (!holder.unknown_24d() && civ3::net::is_multiplayer()) {
				stop_moving(holder);
				civ3::engine::animation_arrive(a.summary());
			}
			civ3::game::the_interface().end_moves();
			if (!civ3::engine::animation_complete(a.summary())) {
				civ3::game::the_interface().update_animations();
				if (civ3::net::is_multiplayer()) {
					civ3::engine::pump_mouse_step();
					civ3::engine::pump_keyboard();
					civ3::net::poll();
				}
			}
		}
	}
	if (!x_wrap && !y_wrap) return;
	const int32_t px = pixel_x(x_wrap ? real_x : to_x), py = pixel_y(y_wrap ? real_y : to_y);
	animations::set_target(a, px, py);
	position(a, px, py);
	if (is_army(u)) {
		if (const Unit top = Unit(units.object(u.army_top_defender()).as<Unit>())) {
			position(top.animation(), px, py);
			animations::set_target(top.animation(), px, py);
		}
	}
}

// Two units' steps together (0x005bb210), the air combat's: each with its
// follow from its (x, y) toward its direction, as a step's animation does
// it (animate_move, across the map's seam too), then the animator run until
// no unit moves (at most 500 times in a network game, where each turn also
// pumps the input and ends the move of the unit's animation's holder unless
// it is in a battle of its own still alive); nothing for a unit that moves
// with escorters that has some.
void animate_moves_together(Unit u, Unit other, int32_t x, int32_t y, int32_t other_x, int32_t other_y, int32_t direction, int32_t other_direction, bool follow, bool other_follow) {
	int32_t direction_slot_storage = direction;
	// The neighbour's offsets, where the original has them, as their
	// addresses are passed on: x in the slot of the unit's direction.
	const civ3::Local<int32_t> offset_x = civ3::local_view<int32_t>(direction_slot_storage);
	civ3::storage_t<int32_t> offset_y_storage{};
	const civ3::Local<int32_t> offset_y = civ3::local_view<int32_t>(offset_y_storage);
	if (u.group_move() && escorters_any(u.escorters())) return;
	const Map map = the_map();
	map::neighbor_offset(direction, offset_x.ptr(), offset_y.ptr());
	int32_t to_x = map::wrap_x(map, x + offset_x);
	int32_t to_y = map::wrap_y(map, offset_y + y);
	map::neighbor_offset(other_direction, offset_x.ptr(), offset_y.ptr());
	int32_t other_to_x = map::wrap_x(map, offset_x + other_x);
	int32_t other_to_y = map::wrap_y(map, other_y + offset_y);
	// A step across the seam: where it lands beyond the edge, and that it does.
	struct Wrap {
		int32_t real = 0;
		bool wrapped = false;
	};
	const auto across = [](int32_t& to, int32_t from, int32_t size, Wrap& w) {
		const int32_t half = size / 2;
		if (to >= half ? from < half && to - from > 2 : from >= half && from - to > 2) {
			w.real = to;
			to = to >= half ? to - size : to + size;
			w.wrapped = true;
		}
	};
	Wrap wrap_x, wrap_y, other_wrap_x, other_wrap_y;
	if (follow) {
		start_moving(u);
		across(to_x, x, map.width(), wrap_x);
		across(to_y, y, map.height(), wrap_y);
		animations::set_target(u.animation(), pixel_x(to_x), pixel_y(to_y));
		u.animation().direction() = direction;
	}
	if (other_follow) {
		start_moving(other);
		across(other_to_x, other_x, map.width(), other_wrap_x);
		across(other_to_y, other_y, map.height(), other_wrap_y);
		animations::set_target(other.animation(), pixel_x(other_to_x), pixel_y(other_to_y));
		other.animation().direction() = other_direction;
	}
	for (int32_t turns = 0; civ3::game::the_interface().moving_count() > 0; ++turns) {
		if (civ3::net::is_multiplayer() && turns >= 500) break;
		civ3::game::the_interface().run_animations();
		if (!civ3::net::is_multiplayer()) continue;
		civ3::engine::pump_keyboard();
		civ3::engine::pump_mouse();
		const Unit holder(u.animation().object().get().as<Unit>());
		const auto dead = [&] {
			return static_cast<int32_t>(static_cast<uint32_t>(max_hit_points(holder)) - static_cast<uint32_t>(holder.damage())) <= 0;
		};
		if (!holder.unknown_24d() || (holder.unknown_24e() && dead())) {
			stop_moving(holder);
			civ3::engine::animation_arrive(u.animation().summary());
		}
	}
	// Each one put at the real tile after a step across the seam.
	const auto settle = [&](Unit w, const Wrap& wx, const Wrap& wy, int32_t tx, int32_t ty) {
		if (!wx.wrapped && !wy.wrapped) return;
		const int32_t px = pixel_x(wx.wrapped ? wx.real : tx), py = pixel_y(wy.wrapped ? wy.real : ty);
		animations::set_target(w.animation(), px, py);
		position(w.animation(), px, py);
	};
	settle(u, wrap_x, wrap_y, to_x, to_y);
	settle(other, other_wrap_x, other_wrap_y, other_to_x, other_to_y);
}

} // namespace civ3::units
