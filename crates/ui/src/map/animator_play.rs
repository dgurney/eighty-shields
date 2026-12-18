//! The animator's plays of its frames: a frame where it runs, frames for
//! a time, and a unit's animation played, with the moves' ends that each
//! frame settles first.

use civ3_base::x86::alldiv;
use civ3_engine::animation::Animation;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::unit::{Unit, UnitRef};

use crate::animator_state::ConsoleRender;
use crate::engine::window::message_pump::{pump_keyboard, pump_mouse_step};
use crate::main_screen::Console;
use crate::map::animator::animator;
use crate::state::UiCx;

mod source_literals {
	pub const STR_DRAW_FOCUS_LOST: &[u8] = b"DRAW ERROR: Focus not on moving unit!\n";
}

impl ConsoleRender {
	/// The animator's units whose moves are being animated, at the end of a
	/// frame (0x004eeb60): one whose animation is complete stops moving and
	/// has the unit the screen shows on its tile drawn again; the others are
	/// put at their targets (AnimationStatus::set_done, with the debug
	/// message of a focus lost) but a unit in a battle of its own, one
	/// fighting where the game is not a network game, and one in an army in
	/// a battle of its own. The list is walked by its places as it shrinks,
	/// as the original walks it.
	pub fn update_moving_units(cx: &mut UiCx<'_>) {
		let mut i = 0;
		while i < animator(cx.ui).moving_count {
			let u = animator(cx.ui).moving[i as usize].expect("a moving unit");
			i += 1;
			if cx.gs.units[u].animation.status.is_done() {
				civ3_game::unit::unit_life::unit_set_moving(&mut cx.rules(), u, 0);
				let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
				let id = cx.ui.console.id;
				if let Some(shown) = Console::unit_at(cx, id, x, y, None) {
					cx.gs.units[shown].animation.redraw_underlying_unit |= 1;
				}
			} else {
				let unit = &cx.gs.units[u];
				if unit.has_animation_focus == 0
					&& (unit.in_battle_animation == 0 || is_multiplayer(cx.gs))
				{
					let army = Unit::containing_army(cx.gs, u);
					if army.is_none_or(|army| cx.gs.units[army].has_animation_focus == 0) {
						cx.gs.units[u].animation.status.set_done();
						civ3_core::process::debug_output(source_literals::STR_DRAW_FOCUS_LOST);
					}
				}
			}
		}
	}

	/// A frame where the animator runs (0x004eeb20), whose update is a tail
	/// jump.
	pub fn update_states(cx: &mut UiCx<'_>) {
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
	pub fn wait_draw(cx: &mut UiCx<'_>, ms: i32, pump: u8) {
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
	pub fn wait_draw_unit(cx: &mut UiCx<'_>, unit: UnitRef, kind: i32, pump: u8) {
		cx.gs.units[unit]
			.animation
			.status
			.set_required_animation(kind);
		run_frame(cx);
		let mut tries = 0;
		while cx.gs.units[unit].animation.status.current_animation != kind {
			if tries == 5 {
				return;
			}
			run_frame(cx);
			tries += 1;
		}
		cx.gs.units[unit].animation.started = 0;
		let mut frames = 0;
		loop {
			let animation = &cx.gs.units[unit].animation;
			let art = animation
				.info
				.expect("a played unit's animation has its art");
			let count =
				cx.es.unit_type_arts[art].anim_length(animation.status.current_animation) as u32;
			if animation.status.current_animation == Animation::IDLE {
				return;
			}
			let last = (if animation.status.current_animation == Animation::FORTIFY {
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
			let animation = &cx.gs.units[unit].animation;
			if animation.info.is_none() {
				return;
			}
			if animation.frame >= last as i32 || animation.started != 0 || frames >= 400 {
				return;
			}
			let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
			let map = &cx.gs.scenario.map;
			if !(0..map.width).contains(&x) || !(0..map.height).contains(&y) {
				return;
			}
		}
	}
}

/// The animator's frame where it runs, the moves' ends first where any
/// unit moves: ConsoleRender::update_states's body, which ConsoleRender::wait_draw and
/// ConsoleRender::wait_draw_unit inline at each of their frames (0x004f0034,
/// 0x004f0111, 0x004f014b, 0x004f01c5). Frames are suspended
/// by the animator's flag or while a play-by-email game loads.
fn run_frame(cx: &mut UiCx<'_>) {
	let loading = cx.ui.windows.part::<Console>(cx.ui.console.id).loading != 0;
	if animator(cx.ui).suspend_frames != 0 || (loading && cx.gs.game.is_pbem != 0) {
		return;
	}
	if animator(cx.ui).moving_count > 0 {
		ConsoleRender::update_moving_units(cx);
	}
	ConsoleRender::update_frame(cx);
}

/// The person's input taken in the animator's plays: the keyboard's, a step
/// of the mouse's, and a network game's messages.
fn take_input(cx: &mut UiCx<'_>) {
	pump_keyboard(cx);
	pump_mouse_step(cx);
	let UiCx { gs, es, ui } = cx;
	civ3_game::interface::Network::poll(&mut **ui, gs, es);
}
