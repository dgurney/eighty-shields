//! The animator's plays of its frames: a frame where it runs, frames for
//! a time, and a unit's animation played, with the moves' ends that each
//! frame settles first.

use civ3_base::x86::alldiv;
use civ3_engine::animation::{Animation, AnimationSummary};
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::unit::{Unit, UnitRef};

use crate::animator_state::Animator;
use crate::engine::window::message_pump::{pump_keyboard, pump_mouse_step};
use crate::main_screen::MainScreen;
use crate::map::animator::animator;
use crate::state::UiCx;

mod source_literals {
	civ3_base::string!(pub str_draw_focus_lost = b"DRAW ERROR: Focus not on moving unit!\n");
}

impl Animator {
	/// The animator's units whose moves are being animated, at the end of a
	/// frame (0x004eeb60): one whose animation is complete stops moving and
	/// has the unit the screen shows on its tile drawn again; the others are
	/// put at their targets (AnimationSummary::arrive, with the debug
	/// message of a focus lost) but a unit in a battle of its own, one
	/// fighting where the game is not a network game, and one in an army in
	/// a battle of its own. The list is walked by its places as it shrinks,
	/// as the original walks it.
	pub fn end_moves(cx: &mut UiCx<'_>) {
		let mut i = 0;
		while i < animator(cx.ui).moving_count {
			let u = animator(cx.ui).moving[i as usize].expect("a moving unit");
			i += 1;
			if AnimationSummary::complete(&cx.gs.units[u].animation) {
				civ3_game::unit::unit_life::unit_set_moving(&mut cx.rules(), u, 0);
				let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
				let id = cx.ui.main_screen.id;
				if let Some(shown) = MainScreen::unit_at(cx, id, x, y, None) {
					cx.gs.units[shown].animation.unknown_12c |= 1;
				}
			} else {
				let unit = &cx.gs.units[u];
				if unit.unknown_24d == 0 && (unit.unknown_24e == 0 || is_multiplayer(cx.gs)) {
					let army = Unit::containing_army(cx.gs, u);
					if army.is_none_or(|army| cx.gs.units[army].unknown_24d == 0) {
						AnimationSummary::arrive(&mut cx.gs.units[u].animation);
						civ3_core::process::debug_output(
							source_literals::str_draw_focus_lost.get(),
						);
					}
				}
			}
		}
	}

	/// A frame where the animator runs (0x004eeb20), whose update is a tail
	/// jump.
	pub fn run(cx: &mut UiCx<'_>) {
		run_frame(cx);
	}

	/// Frames played for `ms` milliseconds (0x004f0010): the counter read at
	/// the start (0x004f0025); then each frame where the animator runs, with
	/// `pump` or in a network game the person's input taken at the first and
	/// every tenth after it, and the counter read again (0x004f009b), until
	/// its count since the start, in milliseconds of the animator's
	/// frequency (the C runtime's 64-bit multiplication and signed
	/// division, __allmul and __alldiv), is `ms` or more. At least one
	/// frame, whatever `ms`.
	pub fn wait(cx: &mut UiCx<'_>, ms: i32, pump: u8) {
		let start = civ3_core::timer::counter();
		// The frames' count wraps as the original's `inc`, past any wait's.
		let mut frames: u32 = 0;
		loop {
			run_frame(cx);
			if (pump != 0 || is_multiplayer(cx.gs)) && (frames as i32) % 10 == 0 {
				take_input(cx);
			}
			let now = civ3_core::timer::counter();
			let ticks = (now as u64).wrapping_sub(start as u64);
			let frequency = animator(cx.ui).frequency;
			if alldiv(ticks.wrapping_mul(1000) as i64, frequency) >= i64::from(ms) {
				return;
			}
			frames = frames.wrapping_add(1);
		}
	}

	/// A unit's animation of `kind` played (0x004f00f0): the kind queued and
	/// a frame where the animator runs; where the animation does not play it
	/// yet, up to five frames more until it does, else nothing more. Then
	/// its start mark cleared and frames until the animation ends: each
	/// takes its kind's frames from its art first and ends at once on the
	/// idle kind; else a frame where the animator runs and, with `pump` or
	/// in a network game, the person's input taken at the first and every
	/// tenth after it, until the unit has no art, the animation is on its
	/// kind's last frame (a fortification's one before it) or started
	/// again, 400 frames have played, or the unit is off the map.
	pub fn play_unit(cx: &mut UiCx<'_>, u: UnitRef, kind: i32, pump: u8) {
		// The summary's setter of its dword at 8 (method_set_dword_at_8,
		// 0x00403cc0), folded with others.
		cx.gs.units[u].animation.queued_kind = kind;
		run_frame(cx);
		if cx.gs.units[u].animation.kind != kind {
			let mut tries = 0;
			loop {
				run_frame(cx);
				if cx.gs.units[u].animation.kind == kind {
					break;
				}
				tries += 1;
				if tries >= 5 {
					return;
				}
			}
		}
		cx.gs.units[u].animation.started = 0;
		let mut frames = 0;
		loop {
			let a = &cx.gs.units[u].animation;
			let art = a.info.expect("a played unit's animation has its art");
			let count = cx.es.unit_type_arts[art].frame_count(a.kind) as u32;
			if a.kind == Animation::idle {
				return;
			}
			let last = (if a.kind == Animation::fortify {
				count.wrapping_sub(1)
			} else {
				count
			})
			.wrapping_sub(1);
			run_frame(cx);
			if (pump != 0 || is_multiplayer(cx.gs)) && frames % 10 == 0 {
				take_input(cx);
			}
			frames += 1;
			let a = &cx.gs.units[u].animation;
			if a.info.is_none() {
				return;
			}
			if a.frame >= last as i32 || a.started != 0 || frames >= 400 {
				return;
			}
			let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
			let map = &cx.gs.scenario.map;
			if x < 0 || x >= map.width || y < 0 || y >= map.height {
				return;
			}
		}
	}
}

/// The animator's frame where it runs, the moves' ends first where any
/// unit moves: Animator::run's body, which Animator::wait and
/// Animator::play_unit inline at each of their frames (0x004f0034,
/// 0x004f0111, 0x004f014b, 0x004f01c5). It does not run while its 0x1910
/// is set, which nothing but its reset and its constructor writes, nor
/// while a game loads (the screen's `loading`) that is a play-by-email one.
fn run_frame(cx: &mut UiCx<'_>) {
	let loading =
		cx.ui
			.windows
			.part::<MainScreen>(cx.ui.main_screen.id)
			.loading != 0;
	if animator(cx.ui).unknown_1910 != 0 || (loading && cx.gs.game.is_pbem != 0) {
		return;
	}
	if animator(cx.ui).moving_count > 0 {
		Animator::end_moves(cx);
	}
	Animator::update(cx);
}

/// The person's input taken in the animator's plays: the keyboard's, a step
/// of the mouse's, and a network game's messages.
fn take_input(cx: &mut UiCx<'_>) {
	pump_keyboard(cx);
	pump_mouse_step(cx);
	let UiCx { gs, es, ui } = cx;
	civ3_game::interface::Network::poll(&mut **ui, gs, es);
}
