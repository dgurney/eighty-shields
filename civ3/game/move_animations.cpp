// The animations of a unit's move to the next tile: a step that the
// animator plays, and a battle's slide, timed against the clock; and the
// animator's plays of its frames that they and the battles wait on.

#include "civ3/game/unit_state.h"
#include "civ3/guest/frame.h"
#include "civ3/game/map_queries.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/game/scenario.h"
#include "civ3/game/native/unit_life.h"
#include "civ3/net/multiplayer.h"
#include "civ3/guest/override.h"
#include "civ3/net/poll.h"
#include "civ3/engine/animation.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/unit.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"
#include "platform/process.h"
#include "platform/input.h"
#include "platform/timer.h"

namespace {
namespace source_literals {

CIV3_STRING(str_draw_focus_lost, "DRAW ERROR: Focus not on moving unit!\n");

} // namespace source_literals
} // namespace

namespace civ3::units {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The map's pixels of a tile's x and y, before the animation's setters
// add half a tile: the original's signed division of the shifted value.
int32_t pixel_x(int32_t x) { return static_cast<int32_t>(u32(x) << 7) / 2; }
int32_t pixel_y(int32_t y) { return static_cast<int32_t>(u32(y) << 6) / 2; }

Animator animator() { return civ3::the_animator(); }

bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }

void position(Animation a, int32_t x, int32_t y) {
	civ3::engine::animation_set_position(a, x, y);
}

int32_t facing(int32_t dx, int32_t dy) {
	return civ3::map::direction(dx, dy);
}

bool is_army(Unit u) {
	const biq::UnitType type = civ3::the_scenario().unit_types()[u32(u.type())];
	return biq::unit_type::has_ability(type, biq::UnitType::army);
}

// Its animator's list of the units whose moves it animates: in it, the
// unit's `moving` set.
void start_moving(Unit u) {
	if (!u.moving()) civ3::ui::animator_add_moving(civ3::the_animator(), u);
	u.moving() = 1;
}
void stop_moving(Unit u) {
	if (u.moving()) ui::animator_drop_unit(animator(), u);
	u.moving() = 0;
}

// The kind an animation queues: animation 4's folded setter of its dword at
// 8 (method_set_dword_at_8, 0x00403cc0), on its summary.
constexpr int32_t walk = 1, army_walk = 2;

// The C runtime's signed 64-bit division (__alldiv, 0x0064b920): the
// quotient of the magnitudes, negated where the signs differ, wrapping as
// it does for the least value by -1, and its divide error for 0.
int64_t alldiv(int64_t a, int64_t b) {
	if (b == 0) divide_error("__alldiv");
	const uint64_t ua = a < 0 ? 0 - static_cast<uint64_t>(a) : static_cast<uint64_t>(a);
	const uint64_t ub = b < 0 ? 0 - static_cast<uint64_t>(b) : static_cast<uint64_t>(b);
	const uint64_t q = ua / ub;
	return static_cast<int64_t>((a < 0) != (b < 0) ? 0 - q : q);
}

// The virtual keys of Caps Lock and Shift.
constexpr uint32_t vk_capital = 0x14, vk_shift = 0x10;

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
	const bool caps = (platform::input::key_state(vk_capital) & 1) != 0;
	const bool shift = (platform::input::asynchronous_key_state(vk_shift) >> 8 & 0xff) != 0;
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
			if (elapsed < static_cast<int64_t>(due / steps)) ui::animator_update(animator());
			px += step_x;
			py += step_y;
			due += ms;
		}
	}
	stop_moving(u);
	position(a, to_x, to_y);
	animations::set_target(a, to_x, to_y);
	civ3::the_animator().animating() = 1;
	civ3::ui::animator_run(civ3::the_animator());
	civ3::the_animator().animating() = 0;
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
		const Animator an = animator();
		for (int32_t turns = 0; an.moving_count() > 0;) {
			if (multiplayer() && turns >= 200) break;
			++turns;
			ui::animator_collect_units(an);
			const Unit holder(a.object().get().as<Unit>());
			if (!holder.unknown_24d() && multiplayer()) {
				stop_moving(holder);
				civ3::engine::animation_arrive(a.summary());
			}
			ui::animator_end_moves(an);
			if (!civ3::engine::animation_complete(a.summary())) {
				ui::animator_update(an);
				if (multiplayer()) {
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
	const Animator an = animator();
	for (int32_t turns = 0; an.moving_count() > 0; ++turns) {
		if (multiplayer() && turns >= 500) break;
		civ3::ui::animator_run(civ3::the_animator());
		if (!multiplayer()) continue;
		civ3::engine::pump_keyboard();
		civ3::engine::pump_mouse();
		const Unit holder(u.animation().object().get().as<Unit>());
		const auto dead = [&] {
			return static_cast<int32_t>(u32(max_hit_points(holder)) - u32(holder.damage())) <= 0;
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

namespace civ3::ui {

// The animator's units whose moves are being animated, at the end of a
// frame (0x004eeb60): one whose animation is complete stops moving and has
// the unit the screen shows on its tile drawn again; the others are put at
// their targets (animation_arrive, with the debug message of a focus lost)
// but a unit in a battle of its own, one fighting where the game is not a
// network game, and one in an army in a battle of its own. The list is
// walked by its places as it shrinks, as the original walks it.
void animator_end_moves(Animator self) {
	for (int32_t i = 0; i < self.moving_count(); ++i) {
		const Unit u(self.moving()[static_cast<uint32_t>(i)]);
		const Animation a = u.animation();
		if (civ3::engine::animation_complete(a.summary())) {
			civ3::game::unit_set_moving(u, 0);
			const MainScreen screen = civ3::the_main_screen();
			if (const Unit shown = main_screen_unit_at(screen, u.x(), u.y(), Unit::none()))
				shown.animation().unknown_12c() |= 1;
		} else if (!u.unknown_24d() && (!u.unknown_24e() || units::multiplayer())) {
			const Unit army = units::containing_army(u);
			if (!army || !army.unknown_24d()) {
				civ3::engine::animation_arrive(a.summary());
				platform::process::debug_output(civ3::host_text(::source_literals::str_draw_focus_lost.ptr()));
			}
		}
	}
}

namespace {

// The animator's frame where it runs, the moves' ends first where any unit
// moves: animator_run's body, which animator_wait and animator_play_unit
// inline at each of their frames (0x004f0034, 0x004f0111, 0x004f014b,
// 0x004f01c5). It does not run while its 0x1910 is set, which nothing but
// its reset and its constructor writes (civ3/ui/animator.cpp), nor while a
// game loads (the screen's `loading`) that is a play-by-email one.
void run_frame(Animator self) {
	if (self.unknown_1910() || (civ3::loading_game() && the_game().is_pbem())) return;
	if (self.moving_count() > 0) animator_end_moves(self);
	animator_update(self);
}

// The person's input taken in the animator's plays: the keyboard's, a step
// of the mouse's, and a network game's messages.
void take_input() {
	civ3::engine::pump_keyboard();
	civ3::engine::pump_mouse_step();
	civ3::net::poll();
}

} // namespace

// A frame where the animator runs (0x004eeb20), whose update is a tail jump.
void animator_run(Animator self) { run_frame(self); }

// Frames played for `ms` milliseconds (0x004f0010): the counter read at the
// start (0x004f0025); then each frame where the animator runs, with `pump`
// or in a network game the person's input taken at the first and every
// tenth after it, and the counter read again (0x004f009b), until its count
// since the start, in milliseconds of the animator's frequency (the C
// runtime's 64-bit multiplication and signed division, __allmul and
// __alldiv), is `ms` or more. At least one frame, whatever `ms`.
void animator_wait(Animator self, int32_t ms, uint8_t pump) {
	const int64_t start = platform::timer::counter();

	// The frames' count wraps as the original's `inc`, past any wait's.
	for (uint32_t frames = 0;; ++frames) {
		run_frame(self);
		if ((pump || units::multiplayer()) && static_cast<int32_t>(frames) % 10 == 0) take_input();
		const int64_t now = platform::timer::counter();
		const uint64_t ticks = static_cast<uint64_t>(now) - static_cast<uint64_t>(start);
		if (units::alldiv(static_cast<int64_t>(ticks * 1000u), self.frequency().get()) >= ms) return;
	}
}

// A unit's animation of `kind` played (0x004f00f0): the kind queued and a
// frame where the animator runs; where the animation does not play it yet,
// up to five frames more until it does, else nothing more. Then its start
// mark cleared and frames until the animation ends: each takes its kind's
// frames from its art first and ends at once on the idle kind; else a frame
// where the animator runs and, with `pump` or in a network game, the
// person's input taken at the first and every tenth after it, until the
// unit has no art, the animation is on its kind's last frame (a
// fortification's one before it) or started again, 400 frames have played,
// or the unit is off the map.
void animator_play_unit(Animator self, Unit u, int32_t kind, uint8_t pump) {
	const Animation a = u.animation();
	// The summary's setter of its dword at 8 (method_set_dword_at_8,
	// 0x00403cc0), folded with others.
	a.queued_kind() = kind;
	run_frame(self);
	if (a.kind() != kind) {
		for (int32_t tries = 0;;) {
			run_frame(self);
			if (a.kind() == kind) break;
			if (++tries >= 5) return;
		}
	}
	a.started() = 0;
	const Map map = the_map();
	for (int32_t frames = 0;;) {
		const auto count = static_cast<uint32_t>(animations::art_frame_count(a.info().get().as<civ3::UnitTypeArt>(), a.kind()));
		if (a.kind() == Animation::idle) return;
		const uint32_t last = (a.kind() == Animation::fortify ? count - 1 : count) - 1;
		run_frame(self);
		if ((pump || units::multiplayer()) && frames % 10 == 0) take_input();
		++frames;
		if (!a.info().get()) return;
		if (a.frame() >= static_cast<int32_t>(last) || a.started() || frames >= 400) return;
		if (u.x() < 0 || u.x() >= map.width() || u.y() < 0 || u.y() >= map.height()) return;
	}
}

} // namespace civ3::ui

