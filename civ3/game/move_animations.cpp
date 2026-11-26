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

using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The map's pixels of a tile's x and y, before the animation's setters
// add half a tile: the original's signed division of the shifted value.
int32_t pixel_x(int32_t x) { return static_cast<int32_t>(u32(x) << 7) / 2; }
int32_t pixel_y(int32_t y) { return static_cast<int32_t>(u32(y) << 6) / 2; }

Animator animator(const Cpu& c) { return civ3::the_animator(c); }

bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
	depth)) != 0; }

void position(Cpu& c, uint32_t depth, Animation a, int32_t x, int32_t y) {
	civ3::direct_at<civ3::engine::animation_set_position>(c, depth, a, x, y);
}

int32_t facing(Cpu& c, uint32_t depth, int32_t dx, int32_t dy) {
	return civ3::direct_at<civ3::map::direction>(c, depth, dx, dy);
}

bool is_army(Cpu& c, uint32_t depth, Unit u) {
	const biq::UnitType type = civ3::the_scenario(c).unit_types()[u32(u.type())];
	return direct_at<biq::unit_type::has_ability>(c, depth, type, biq::UnitType::army);
}

// Its animator's list of the units whose moves it animates: in it, the
// unit's `moving` set.
void start_moving(Cpu& c, uint32_t depth, Unit u) {
	if (!u.moving()) civ3::direct_at<civ3::ui::animator_add_moving>(c, depth, civ3::the_animator(c),
		u);
	u.moving() = 1;
}
void stop_moving(Cpu& c, uint32_t depth, Unit u) {
	if (u.moving()) direct_at<ui::animator_drop_unit>(c, depth, animator(c), u);
	u.moving() = 0;
}

// The kind an animation queues: animation 4's folded setter of its dword at
// 8 (method_set_dword_at_8, 0x00403cc0), on its summary.
constexpr int32_t walk = 1, army_walk = 2;

// The C runtime's signed 64-bit division (__alldiv, 0x0064b920): the
// quotient of the magnitudes, negated where the signs differ, wrapping as
// it does for the least value by -1, and its divide error for 0.
int64_t alldiv(Cpu& c, int64_t a, int64_t b) {
	if (b == 0) divide_error(c, "__alldiv");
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
void animate_battle_move(Cpu& c, Unit u, int32_t x, int32_t y, int32_t steps, int32_t ms) {
	// The clock's frequency and its counts at the start and at each step,
	// where the original's frame has them, as their addresses are passed on.
	constexpr uint32_t depth = 0x20;
	const civ3::Local<int64_t> frequency = civ3::Frame(c).local<int64_t>(0x10);
	const civ3::Local<int64_t> start = civ3::Frame(c).local<int64_t>(0x18);
	const civ3::Local<int64_t> now = civ3::Frame(c).local<int64_t>(0x20);
	const int32_t from_x = pixel_x(u.x()), from_y = pixel_y(u.y());
	const int32_t to_x = pixel_x(x), to_y = pixel_y(y);
	const int32_t dx = to_x - from_x, dy = to_y - from_y;
	const bool caps = (platform_at<platform::input::key_state>(c, depth, vk_capital) & 1) != 0;
	const bool shift = (platform_at<platform::input::asynchronous_key_state>(c, depth, vk_shift) >> 8 & 0xff) != 0;
	if (shift != caps) ms /= 10;
	platform_at<platform::timer::frequency>(c, depth, frequency.ptr());
	start_moving(c, depth, u);
	const Animation a = u.animation();
	a.queued_kind() = walk;
	a.direction() = facing(c, depth, x - u.x(), y - u.y());
	platform_at<platform::timer::counter>(c, depth, start.ptr());
	if (steps > 1) {
		const IdList units = the_unit_list(c);
		const int32_t step_x = dx / steps, step_y = dy / steps;
		int32_t px = step_x + from_x, py = step_y + from_y, due = ms;
		for (int32_t left = steps - 1; left != 0; --left) {
			platform_at<platform::timer::counter>(c, depth, now.ptr());
			position(c, depth, a, px, py);
			direct_at<animations::set_target>(c, depth, a, px, py);
			if (is_army(c, depth, u) && u.army_top_defender() != -1) {
				// The original takes the defender's animation at 0x27c of
				// whatever the list gives, a null defender's too.
				position(c, depth, Unit(c, units.object(u.army_top_defender()).as<Unit>()).animation(), px, py);
				direct_at<animations::set_target>(c, depth, Unit(c, units.object(u.army_top_defender()).as<Unit>()).animation(), px, py);
			}

			const auto ticks = static_cast<uint64_t>(now.get()) - static_cast<uint64_t>(start.get());
			const int64_t elapsed = alldiv(c, static_cast<int64_t>(ticks * 1000u), frequency.get());
			if (elapsed < static_cast<int64_t>(due / steps)) direct_at<ui::animator_update>(c, depth, animator(c));
			px += step_x;
			py += step_y;
			due += ms;
		}
	}
	stop_moving(c, depth, u);
	position(c, depth, a, to_x, to_y);
	direct_at<animations::set_target>(c, depth, a, to_x, to_y);
	civ3::the_animator(c).animating() = 1;
	civ3::direct_at<civ3::ui::animator_run>(c, depth, civ3::the_animator(c));
	civ3::the_animator(c).animating() = 0;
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
void animate_move(Cpu& c, Unit u, int32_t x, int32_t y, int32_t direction, uint8_t follow, uint8_t fast) {
	// The neighbour's offsets, where the original's frame has them, as their
	// addresses are passed on.
	constexpr uint32_t depth = 8;
	const civ3::Local<int32_t> offset_x = civ3::Frame(c).local<int32_t>(8);
	const civ3::Local<int32_t> offset_y = civ3::Frame(c).local<int32_t>(4);
	if (u.group_move() && direct_at<escorters_any>(c, depth, u.escorters())) return;
	if (direction >= 9) direction = direct_at<map::neighbor_direction>(c, depth, direction);
	direct_at<map::neighbor_offset>(c, depth, direction, offset_x.ptr(), offset_y.ptr());
	const Map map = the_map(c);
	int32_t to_x = direct_at<map::wrap_x>(c, depth, map, offset_x + x);
	int32_t to_y = direct_at<map::wrap_y>(c, depth, map, offset_y + y);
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
	const IdList units = the_unit_list(c);
	const Animation a = u.animation();
	if (!follow) {
		direct_at<animate_battle_move>(c, depth, u, to_x, to_y, 9, fast ? 50 : 100);
	} else {
		start_moving(c, depth, u);
		const int32_t px = pixel_x(to_x), py = pixel_y(to_y);
		direct_at<animations::set_target>(c, depth, a, px, py);
		const int32_t dx = to_x - x, dy = to_y - y;
		a.direction() = facing(c, depth, dx, dy);
		if (is_army(c, depth, u)) {
			if (const Unit top = Unit(c, units.object(u.army_top_defender()).as<Unit>())) {
				direct_at<animations::set_target>(c, depth, top.animation(), px, py);
				top.animation().direction() = facing(c, depth, dx, dy);
				top.animation().queued_kind() = army_walk;
			}
		}
		const Animator an = animator(c);
		for (int32_t turns = 0; an.moving_count() > 0;) {
			if (multiplayer(c, depth) && turns >= 200) break;
			++turns;
			direct_at<ui::animator_collect_units>(c, depth, an);
			const Unit holder(c, a.object().get().as<Unit>());
			if (!holder.unknown_24d() && multiplayer(c, depth)) {
				stop_moving(c, depth, holder);
				civ3::direct_at<civ3::engine::animation_arrive>(c, depth,
					a.summary());
			}
			direct_at<ui::animator_end_moves>(c, depth, an);
			if (!civ3::direct_at<civ3::engine::animation_complete>(c, depth,
				a.summary())) {
				direct_at<ui::animator_update>(c, depth, an);
				if (multiplayer(c, depth)) {
					civ3::direct_at<civ3::engine::pump_mouse_step>(c, depth);
					civ3::direct_at<civ3::engine::pump_keyboard>(c, depth);
					civ3::direct_at<civ3::net::poll>(c, depth);
				}
			}
		}
	}
	if (!x_wrap && !y_wrap) return;
	const int32_t px = pixel_x(x_wrap ? real_x : to_x), py = pixel_y(y_wrap ? real_y : to_y);
	direct_at<animations::set_target>(c, depth, a, px, py);
	position(c, depth, a, px, py);
	if (is_army(c, depth, u)) {
		if (const Unit top = Unit(c, units.object(u.army_top_defender()).as<Unit>())) {
			position(c, depth, top.animation(), px, py);
			direct_at<animations::set_target>(c, depth, top.animation(), px, py);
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
void animate_moves_together(Cpu& c, Unit u, Unit other, int32_t x, int32_t y, int32_t other_x, int32_t other_y,
                            int32_t direction, int32_t other_direction, bool follow, bool other_follow) {
	// The neighbour's offsets, where the original has them, as their
	// addresses are passed on: x in the slot of the unit's direction.
	constexpr uint32_t depth = 0x20;
	const civ3::Local<int32_t> offset_x = civ3::Frame(c).arg<int32_t>(5);
	const civ3::Local<int32_t> offset_y = civ3::Frame(c).local<int32_t>(0x20);
	if (u.group_move() && direct_at<escorters_any>(c, depth, u.escorters())) return;
	const Map map = the_map(c);
	direct_at<map::neighbor_offset>(c, depth, direction, offset_x.ptr(), offset_y.ptr());
	int32_t to_x = direct_at<map::wrap_x>(c, depth, map, x + offset_x);
	int32_t to_y = direct_at<map::wrap_y>(c, depth, map, offset_y + y);
	direct_at<map::neighbor_offset>(c, depth, other_direction, offset_x.ptr(), offset_y.ptr());
	int32_t other_to_x = direct_at<map::wrap_x>(c, depth, map, offset_x + other_x);
	int32_t other_to_y = direct_at<map::wrap_y>(c, depth, map, other_y + offset_y);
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
		start_moving(c, depth, u);
		across(to_x, x, map.width(), wrap_x);
		across(to_y, y, map.height(), wrap_y);
		direct_at<animations::set_target>(c, depth, u.animation(), pixel_x(to_x), pixel_y(to_y));
		u.animation().direction() = direction;
	}
	if (other_follow) {
		start_moving(c, depth, other);
		across(other_to_x, other_x, map.width(), other_wrap_x);
		across(other_to_y, other_y, map.height(), other_wrap_y);
		direct_at<animations::set_target>(c, depth, other.animation(), pixel_x(other_to_x), pixel_y(other_to_y));
		other.animation().direction() = other_direction;
	}
	const Animator an = animator(c);
	for (int32_t turns = 0; an.moving_count() > 0; ++turns) {
		if (multiplayer(c, depth) && turns >= 500) break;
		civ3::direct_at<civ3::ui::animator_run>(c, depth, civ3::the_animator(c));
		if (!multiplayer(c, depth)) continue;
		civ3::direct_at<civ3::engine::pump_keyboard>(c, depth);
		civ3::direct_at<civ3::engine::pump_mouse>(c, depth);
		const Unit holder(c, u.animation().object().get().as<Unit>());
		const auto dead = [&] {
			return static_cast<int32_t>(u32(direct_at<max_hit_points>(c, depth, holder)) - u32(holder.damage())) <= 0;
		};
		if (!holder.unknown_24d() || (holder.unknown_24e() && dead())) {
			stop_moving(c, depth, holder);
			civ3::direct_at<civ3::engine::animation_arrive>(c, depth,
				u.animation().summary());
		}
	}
	// Each one put at the real tile after a step across the seam.
	const auto settle = [&](Unit w, const Wrap& wx, const Wrap& wy, int32_t tx, int32_t ty) {
		if (!wx.wrapped && !wy.wrapped) return;
		const int32_t px = pixel_x(wx.wrapped ? wx.real : tx), py = pixel_y(wy.wrapped ? wy.real : ty);
		direct_at<animations::set_target>(c, depth, w.animation(), px, py);
		position(c, depth, w.animation(), px, py);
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
void animator_end_moves(rc::Cpu& c, Animator self) {
	constexpr uint32_t depth = 0;
	for (int32_t i = 0; i < self.moving_count(); ++i) {
		const Unit u(c, self.moving()[static_cast<uint32_t>(i)]);
		const Animation a = u.animation();
		if (civ3::direct_at<civ3::engine::animation_complete>(c, depth,
			a.summary())) {
			civ3::direct_at<civ3::game::unit_set_moving>(c, depth, u, 0);
			const MainScreen screen = civ3::the_main_screen(c);
			if (const Unit shown = direct_at<main_screen_unit_at>(c, depth, screen, u.x(), u.y(), Unit::none(c)))
				shown.animation().unknown_12c() |= 1;
		} else if (!u.unknown_24d() && (!u.unknown_24e() || units::multiplayer(c, depth))) {
			const Unit army = direct_at<units::containing_army>(c, depth, u);
			if (!army || !army.unknown_24d()) {
				civ3::direct_at<civ3::engine::animation_arrive>(c, depth,
					a.summary());
				platform::process::debug_output(c, civ3::to_platform(::source_literals::str_draw_focus_lost.ptr()));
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
void run_frame(rc::Cpu& c, uint32_t depth, Animator self) {
	if (self.unknown_1910() || (civ3::loading_game(c) && the_game(c).is_pbem())) return;
	if (self.moving_count() > 0) direct_at<animator_end_moves>(c, depth, self);
	direct_at<animator_update>(c, depth, self);
}

// The person's input taken in the animator's plays: the keyboard's, a step
// of the mouse's, and a network game's messages.
void take_input(rc::Cpu& c, uint32_t depth) {
	civ3::direct_at<civ3::engine::pump_keyboard>(c, depth);
	civ3::direct_at<civ3::engine::pump_mouse_step>(c, depth);
	civ3::direct_at<civ3::net::poll>(c, depth);
}

} // namespace

// A frame where the animator runs (0x004eeb20), whose update is a tail jump.
void animator_run(rc::Cpu& c, Animator self) { run_frame(c, 0, self); }

// Frames played for `ms` milliseconds (0x004f0010): the counter read at the
// start (0x004f0025); then each frame where the animator runs, with `pump`
// or in a network game the person's input taken at the first and every
// tenth after it, and the counter read again (0x004f009b), until its count
// since the start, in milliseconds of the animator's frequency (the C
// runtime's 64-bit multiplication and signed division, __allmul and
// __alldiv), is `ms` or more. At least one frame, whatever `ms`.
void animator_wait(rc::Cpu& c, Animator self, int32_t ms, uint8_t pump) {
	// The counts at the start and at each frame, where the original's frame
	// has them, as their addresses are passed on.
	constexpr uint32_t depth = 0x10;
	const civ3::Local<int64_t> start = civ3::Frame(c).local<int64_t>(8);
	const civ3::Local<int64_t> now = civ3::Frame(c).local<int64_t>(0x10);
	platform_at<platform::timer::counter>(c, depth, start.ptr());

	// The frames' count wraps as the original's `inc`, past any wait's.
	for (uint32_t frames = 0;; ++frames) {
		run_frame(c, depth, self);
		if ((pump || units::multiplayer(c, depth)) && static_cast<int32_t>(frames) % 10 == 0) take_input(c, depth);
		platform_at<platform::timer::counter>(c, depth, now.ptr());
		const uint64_t ticks = static_cast<uint64_t>(now.get()) - static_cast<uint64_t>(start.get());
		if (units::alldiv(c, static_cast<int64_t>(ticks * 1000u), self.frequency().get()) >= ms) return;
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
void animator_play_unit(rc::Cpu& c, Animator self, Unit u, int32_t kind, uint8_t pump) {
	constexpr uint32_t depth = 0;
	const Animation a = u.animation();
	// The summary's setter of its dword at 8 (method_set_dword_at_8,
	// 0x00403cc0), folded with others.
	a.queued_kind() = kind;
	run_frame(c, depth, self);
	if (a.kind() != kind) {
		for (int32_t tries = 0;;) {
			run_frame(c, depth, self);
			if (a.kind() == kind) break;
			if (++tries >= 5) return;
		}
	}
	a.started() = 0;
	const Map map = the_map(c);
	for (int32_t frames = 0;;) {
		const auto count = static_cast<uint32_t>(direct_at<animations::art_frame_count>(c, depth, a.info().get().as<civ3::UnitTypeArt>(), a.kind()));
		if (a.kind() == Animation::idle) return;
		const uint32_t last = (a.kind() == Animation::fortify ? count - 1 : count) - 1;
		run_frame(c, depth, self);
		if ((pump || units::multiplayer(c, depth)) && frames % 10 == 0) take_input(c, depth);
		++frames;
		if (!a.info().get()) return;
		if (a.frame() >= static_cast<int32_t>(last) || a.started() || frames >= 400) return;
		if (u.x() < 0 || u.x() >= map.width() || u.y() < 0 || u.y() >= map.height()) return;
	}
}

} // namespace civ3::ui

CIV3_ADAPTER(animator_end_moves, civ3::ui::animator_end_moves);
CIV3_ADAPTER(animator_run, civ3::ui::animator_run);
CIV3_ADAPTER(animator_wait, civ3::ui::animator_wait);
CIV3_ADAPTER(animator_play_unit, civ3::ui::animator_play_unit);
CIV3_ADAPTER(unit_animate_moves_together, civ3::units::animate_moves_together);
CIV3_ADAPTER(unit_animate_battle_move, civ3::units::animate_battle_move);
CIV3_ADAPTER(unit_animate_move, civ3::units::animate_move);
