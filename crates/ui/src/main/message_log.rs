//! The interface's message log (GameInterface's), its messages and their
//! places, the jump to them and its progress window.

use civ3_base::text::until_nul;
use civ3_core::timer::milliseconds;
use civ3_engine::drawing::FontRef;
use civ3_engine::regions::{UiRect, WindowId};

use crate::controls::window::{screen_height, screen_width};
use crate::dispatch;
use crate::engine::window::ProgressBar;
use crate::main_screen::{Console, GameInterface};
use crate::state::UiCx;

const MESSAGES_KEPT: i32 = 12;

fn gui<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a GameInterface {
	cx.ui.windows.part::<GameInterface>(id)
}

fn gui_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut GameInterface {
	cx.ui.windows.part_mut::<GameInterface>(id)
}

impl GameInterface {
	pub(crate) const SYSTEM_MESSAGE: i32 = 0x80007fffu32 as i32;
	pub(crate) const SAVE_CONFIRMATION: i32 = -2;

	pub(crate) fn log_line_expired(sender: i32, age_ms: u32) -> bool {
		if sender == Self::SAVE_CONFIRMATION {
			age_ms >= 2_000
		} else {
			age_ms > 14_000
		}
	}

	/// (0x005540d0) A message at (x, y), unless the last one says the
	/// same: its text in the next slot, its place first among the places
	/// (the others moved down one), its colour and time; the jump starting
	/// again at the newest, and the interface refreshed. The last one's
	/// slot before slot 0 is the thirteenth, which no message is put in.
	/// The colour is RGB555's white: the original asks `JGLSys::screen_mask`
	/// (slot 0xb4), which answers 0.
	pub fn add_message(cx: &mut UiCx<'_>, id: WindowId, text: &[u8], x: i32, y: i32) {
		let g = gui(cx, id);
		let last = if g.next_message - 1 < 0 {
			12
		} else {
			g.next_message - 1
		};
		if g.messages[last as usize].view() == until_nul(text) {
			return;
		}
		let g = gui_mut(cx, id);
		g.message_x.copy_within(..MESSAGES_KEPT as usize - 1, 1);
		g.message_y.copy_within(..MESSAGES_KEPT as usize - 1, 1);
		g.message_x[0] = x;
		g.message_y[0] = y;
		g.append_log_line(text, Self::SYSTEM_MESSAGE);
		g.jump_at = 0;
		dispatch::redraw(cx, id);
	}

	/// (0x00554050) A chat's line of a network game (the game poll's kind
	/// chat): `text` in the next slot as it is, its player and time, and
	/// the interface refreshed; unlike GameInterface::add_message it compares nothing
	/// and has no place. A line longer than its slot is cut to it, where
	/// the original's copy runs on into the next slot.
	pub fn add_chat(cx: &mut UiCx<'_>, id: WindowId, text: &[u8], player: i32) {
		gui_mut(cx, id).append_log_line(text, player);
		dispatch::redraw(cx, id);
	}

	/// Chat and save confirmations have no map location. Every occurrence
	/// belongs in the log without changing the events Shift-J jumps to.
	pub(super) fn append_log_line(&mut self, text: &[u8], sender: i32) {
		let next = self.next_message as usize;
		self.messages[next].assign_truncated(text);
		self.message_from[next] = sender;
		self.message_time[next] = milliseconds();
		self.next_message += 1;
		if self.next_message >= MESSAGES_KEPT {
			self.next_message = 0;
		}
	}

	/// (0x005541f0) The main screen centred on the place of the message
	/// the jump is at, the newest again past the twelfth or a place off the
	/// map, and the jump on to the next.
	pub fn goto_next_event(cx: &mut UiCx<'_>, id: WindowId) {
		let on_map = |cx: &UiCx<'_>| {
			let g = gui(cx, id);
			let (x, y) = (
				g.message_x[g.jump_at as usize],
				g.message_y[g.jump_at as usize],
			);
			cx.gs.scenario.map.in_bounds(x, y)
		};
		if gui(cx, id).jump_at >= MESSAGES_KEPT {
			gui_mut(cx, id).jump_at = 0;
		}
		if !on_map(cx) {
			gui_mut(cx, id).jump_at = 0;
		}
		if on_map(cx) {
			let g = gui(cx, id);
			let (x, y) = (
				g.message_x[g.jump_at as usize],
				g.message_y[g.jump_at as usize],
			);
			let screen = cx.ui.console.id;
			Console::center_on(cx, screen, x, y, 0, 0);
		}
		gui_mut(cx, id).jump_at += 1;
	}

	/// (0x00558700) Its progress window stepped (ProgressBar::step)
	/// where it shows.
	pub fn update_progress(cx: &mut UiCx<'_>, id: WindowId, step: u32, text: Option<&[u8]>) {
		if gui(cx, id).progress_open != 0 {
			let progress = gui(cx, id).progress.id;
			ProgressBar::step(cx, progress, step as i32, text);
		}
	}

	/// (0x00558650) Its progress window opened (GameInterface::begin_progress_in_rect) for
	/// `steps`: over the second of its `boxes` where `place` is 0, else (as
	/// all its callers pass 1) in the screen's middle, 200 by 24 pixels, its
	/// text in `font` (every caller passes none).
	pub fn begin_progress(
		cx: &mut UiCx<'_>,
		id: WindowId,
		steps: u32,
		place: i32,
		font: Option<FontRef>,
	) {
		let mut rect = match place {
			0 => {
				let at = gui(cx, id).boxes[1];
				UiRect {
					left: at[0],
					top: at[1],
					right: at[2],
					bottom: at[1] + 0x18,
				}
			}
			1 => {
				let top = screen_height(cx) / 2 - 0x18;
				let left = screen_width(cx) / 2 - 0x64;
				UiRect {
					left,
					top,
					right: left + 0xc8,
					bottom: top + 0x18,
				}
			}
			_ => UiRect::default(),
		};
		GameInterface::begin_progress_in_rect(cx, id, steps as i32, Some(&mut rect), font);
	}
}

#[cfg(test)]
mod tests {
	use super::GameInterface;

	#[test]
	fn only_save_confirmations_expire_after_two_seconds() {
		let expired = GameInterface::log_line_expired;
		assert!(!expired(GameInterface::SAVE_CONFIRMATION, 1_999));
		assert!(expired(GameInterface::SAVE_CONFIRMATION, 2_000));
		for sender in [GameInterface::SYSTEM_MESSAGE, 1] {
			assert!(!expired(sender, 14_000));
			assert!(expired(sender, 14_001));
		}
	}
}
