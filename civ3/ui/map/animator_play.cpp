// The animator's plays of its frames (civ3/include/civ3/ui/animator.h):
// a frame where it runs, frames for a time, and a unit's animation played,
// with the moves' ends that each frame settles first.

#include "civ3/engine/animation.h"
#include "civ3/engine/window.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/unit.h"
#include "civ3/game/unit_state.h"
#include "civ3/guest/hand_written.h"
#include "civ3/guest/override.h"
#include "civ3/guest/platform.h"
#include "civ3/net/multiplayer.h"
#include "civ3/net/poll.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"
#include "platform/process.h"
#include "platform/timer.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace {
namespace source_literals {

CIV3_STRING(str_draw_focus_lost, "DRAW ERROR: Focus not on moving unit!\n");

} // namespace source_literals
} // namespace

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
		} else if (!u.unknown_24d() && (!u.unknown_24e() || civ3::net::is_multiplayer())) {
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
		if ((pump || civ3::net::is_multiplayer()) && static_cast<int32_t>(frames) % 10 == 0) take_input();
		const int64_t now = platform::timer::counter();
		const uint64_t ticks = static_cast<uint64_t>(now) - static_cast<uint64_t>(start);
		if (alldiv(static_cast<int64_t>(ticks * 1000u), self.frequency().get()) >= ms) return;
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
		if ((pump || civ3::net::is_multiplayer()) && frames % 10 == 0) take_input();
		++frames;
		if (!a.info().get()) return;
		if (a.frame() >= static_cast<int32_t>(last) || a.started() || frames >= 400) return;
		if (u.x() < 0 || u.x() >= map.width() || u.y() < 0 || u.y() >= map.height()) return;
	}
}

} // namespace civ3::ui

