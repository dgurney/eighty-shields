// The animations of a unit's move to the next tile: a step that the
// animator plays, and a battle's slide, timed against the clock.

#include "civ3/game/unit_state.h"
#include "civ3/game/interface.h"
#include "civ3/globals.h"
#include "civ3/game/map_queries.h"
#include "civ3/engine/window.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/net/multiplayer.h"
#include "civ3/exe_names.h"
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

void position(Animation* a, int32_t x, int32_t y) {
	a->set_position(x, y);
}

int32_t facing(civ3::GameState& rules_state, int32_t dx, int32_t dy) {
	return civ3::map::direction(rules_state, dx, dy);
}

bool is_army(civ3::GameState& rules_state, Unit* u) {
	biq::UnitType* type = &rules_state.scenario.unit_types[u->type];
	return type->has_ability(biq::UnitType::army);
}

// Its animator's list of the units whose moves it animates: in it, the
// unit's `moving` set.
void start_moving(Unit* u) {
	if (!u->moving) civ3::game::the_interface().add_moving(u);
	u->moving = 1;
}
void stop_moving(Unit* u) {
	if (u->moving) civ3::game::the_interface().drop_moving(u);
	u->moving = 0;
}

// The kind an animation queues: animation 4's folded setter of its dword at
// 8 (method_set_dword_at_8, 0x00403cc0), on its summary.
constexpr int32_t walk = 1, army_walk = 2;

// The virtual keys of Caps Lock and Shift.
constexpr platform::input::Key vk_capital = platform::input::Key::capital, vk_shift = platform::input::Key::shift;

} // namespace

} // namespace civ3::units

// A battle's slide (0x005babb0) to the tile (x, y) in `steps` steps of the
// map's pixels over `ms` milliseconds (a tenth of that where Shift is held
// against Caps Lock): the unit among the animator's moving units, facing
// (x, y), put at each step but the last (an army's top defender with it),
// which the animator shows only while the clock is before the step's time,
// its share of `ms`; so the slide never waits, and lasts as
// long as its shown steps take to present. Then the unit is put at (x, y)
// and the animator run once.
void civ3::Unit::animate_battle_move(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t steps, int32_t ms) {
	Unit* u = this;
	const int32_t from_x = units::pixel_x(u->x), from_y = units::pixel_y(u->y);
	const int32_t to_x = units::pixel_x(x), to_y = units::pixel_y(y);
	const int32_t dx = to_x - from_x, dy = to_y - from_y;
	const bool caps = platform::input::is_key_toggled(units::vk_capital);
	const bool shift = platform::input::is_key_down(units::vk_shift);
	if (shift != caps) ms /= 10;
	const int64_t frequency = platform::timer::frequency();
	units::start_moving(u);
	Animation* a = &u->animation;
	a->queued_kind = units::walk;
	a->direction = units::facing(rules_state, x - u->x, y - u->y);
	const int64_t start = platform::timer::counter();
	if (steps > 1) {
		IdList* units = &rules_state.unit_list;
		const int32_t step_x = dx / steps, step_y = dy / steps;
		int32_t px = step_x + from_x, py = step_y + from_y, due = ms;
		for (int32_t left = steps - 1; left != 0; --left) {
			const int64_t now = platform::timer::counter();
			units::position(a, px, py);
			a->set_target(px, py);
			if (units::is_army(rules_state, u) && u->army_top_defender != -1) {
				// The original takes the defender's animation at 0x27c of
				// whatever the list gives, a null defender's too.
				units::position(&static_cast<Unit*>(units->object(u->army_top_defender))->animation, px, py);
				(&static_cast<Unit*>(units->object(u->army_top_defender))->animation)->set_target(px, py);
			}

			const auto ticks = static_cast<uint64_t>(now) - static_cast<uint64_t>(start);
			const int64_t elapsed = alldiv(static_cast<int64_t>(ticks * 1000u), frequency);
			if (elapsed < static_cast<int64_t>(due / steps)) civ3::game::the_interface().update_animations();
			px += step_x;
			py += step_y;
			due += ms;
		}
	}
	units::stop_moving(u);
	units::position(a, to_x, to_y);
	a->set_target(to_x, to_y);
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
void civ3::Unit::animate_move(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t direction, uint8_t follow, uint8_t fast) {
	Unit* u = this;
	// The neighbour's offsets, where the original's frame has them, as their
	// addresses are passed on.
	int32_t offset_x{};
	int32_t offset_y{};
	if (u->group_move && u->escorters.any()) return;
	if (direction >= 9) direction = map::neighbor_direction(direction);
	map::neighbor_offset(direction, &offset_x, &offset_y);
	Map* map = &rules_state.scenario.map;
	int32_t to_x = map->wrap_x(offset_x + x);
	int32_t to_y = map->wrap_y(offset_y + y);
	// Where it would land across the seam, and that it would.
	int32_t real_x = 0, real_y = 0;
	bool x_wrap = false, y_wrap = false;
	const int32_t width = map->width, half_width = width / 2;
	if (to_x >= half_width ? x < half_width && to_x - x > 2 : x >= half_width && x - to_x > 2) {
		real_x = to_x;
		to_x = to_x >= half_width ? to_x - width : to_x + width;
		x_wrap = true;
	}
	const int32_t height = map->height, half_height = height / 2;
	if (to_y >= half_height ? y < half_height && to_y - y > 2 : y >= half_height && y - to_y > 2) {
		real_y = to_y;
		to_y = to_y >= half_height ? to_y - height : to_y + height;
		y_wrap = true;
	}
	IdList* units = &rules_state.unit_list;
	Animation* a = &u->animation;
	if (!follow) {
		u->animate_battle_move(rules_state, to_x, to_y, 9, fast ? 50 : 100);
	} else {
		units::start_moving(u);
		const int32_t px = units::pixel_x(to_x), py = units::pixel_y(to_y);
		a->set_target(px, py);
		const int32_t dx = to_x - x, dy = to_y - y;
		a->direction = units::facing(rules_state, dx, dy);
		if (units::is_army(rules_state, u)) {
			if (Unit* top = static_cast<Unit*>(units->object(u->army_top_defender))) {
				top->animation.set_target(px, py);
				top->animation.direction = units::facing(rules_state, dx, dy);
				top->animation.queued_kind = units::army_walk;
			}
		}
		for (int32_t turns = 0; civ3::game::the_interface().moving_count() > 0;) {
			if (civ3::net::is_multiplayer() && turns >= 200) break;
			++turns;
			civ3::game::the_interface().collect_units();
			Unit* holder(static_cast<Unit*>(a->object));
			if (!holder->unknown_24d && civ3::net::is_multiplayer()) {
				units::stop_moving(holder);
				a->summary()->AnimationSummary::arrive();
			}
			civ3::game::the_interface().end_moves();
			if (!a->summary()->AnimationSummary::complete()) {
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
	const int32_t px = units::pixel_x(x_wrap ? real_x : to_x), py = units::pixel_y(y_wrap ? real_y : to_y);
	a->set_target(px, py);
	units::position(a, px, py);
	if (units::is_army(rules_state, u)) {
		if (Unit* top = static_cast<Unit*>(units->object(u->army_top_defender))) {
			units::position(&top->animation, px, py);
			top->animation.set_target(px, py);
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
void civ3::Unit::animate_moves_together(civ3::GameState& rules_state, Unit* other, int32_t x, int32_t y, int32_t other_x, int32_t other_y, int32_t direction, int32_t other_direction, bool follow, bool other_follow) {
	Unit* u = this;
	int32_t offset_x = direction;
	// The neighbour's offsets, where the original has them, as their
	// addresses are passed on: x in the slot of the unit's direction.
	int32_t offset_y{};
	if (u->group_move && u->escorters.any()) return;
	Map* map = &rules_state.scenario.map;
	map::neighbor_offset(direction, &offset_x, &offset_y);
	int32_t to_x = map->wrap_x(x + offset_x);
	int32_t to_y = map->wrap_y(offset_y + y);
	map::neighbor_offset(other_direction, &offset_x, &offset_y);
	int32_t other_to_x = map->wrap_x(offset_x + other_x);
	int32_t other_to_y = map->wrap_y(other_y + offset_y);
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
		units::start_moving(u);
		across(to_x, x, map->width, wrap_x);
		across(to_y, y, map->height, wrap_y);
		u->animation.set_target(units::pixel_x(to_x), units::pixel_y(to_y));
		u->animation.direction = direction;
	}
	if (other_follow) {
		units::start_moving(other);
		across(other_to_x, other_x, map->width, other_wrap_x);
		across(other_to_y, other_y, map->height, other_wrap_y);
		other->animation.set_target(units::pixel_x(other_to_x), units::pixel_y(other_to_y));
		other->animation.direction = other_direction;
	}
	for (int32_t turns = 0; civ3::game::the_interface().moving_count() > 0; ++turns) {
		if (civ3::net::is_multiplayer() && turns >= 500) break;
		civ3::game::the_interface().run_animations();
		if (!civ3::net::is_multiplayer()) continue;
		civ3::engine::pump_keyboard();
		civ3::engine::pump_mouse();
		Unit* holder(static_cast<Unit*>(u->animation.object));
		const auto dead = [&] {
			return static_cast<int32_t>(static_cast<uint32_t>(holder->max_hit_points(rules_state)) - static_cast<uint32_t>(holder->damage)) <= 0;
		};
		if (!holder->unknown_24d || (holder->unknown_24e && dead())) {
			units::stop_moving(holder);
			u->animation.summary()->AnimationSummary::arrive();
		}
	}
	// Each one put at the real tile after a step across the seam.
	const auto settle = [&](Unit* w, const Wrap& wx, const Wrap& wy, int32_t tx, int32_t ty) {
		if (!wx.wrapped && !wy.wrapped) return;
		const int32_t px = units::pixel_x(wx.wrapped ? wx.real : tx), py = units::pixel_y(wy.wrapped ? wy.real : ty);
		w->animation.set_target(px, py);
		units::position(&w->animation, px, py);
	};
	settle(u, wrap_x, wrap_y, to_x, to_y);
	settle(other, other_wrap_x, other_wrap_y, other_to_x, other_to_y);
}

