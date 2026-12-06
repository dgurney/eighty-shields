//! The interface's message log (MainGui's), its messages and their
//! places, the jump to them and its progress window.

use civ3_base::text::until_nul;
use civ3_core::timer::milliseconds;
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::regions::{UiRect, WindowId};

use crate::controls::window::{screen_height, screen_width};
use crate::dispatch;
use crate::engine::window::ProgressWindow;
use crate::main_screen::{MainGui, MainScreen};
use crate::state::UiCx;

const messages_kept: i32 = 12;

fn gui<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a MainGui {
	cx.ui.windows.part::<MainGui>(id)
}

fn gui_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut MainGui {
	cx.ui.windows.part_mut::<MainGui>(id)
}

impl MainGui {
	/// (0x005540d0) A message at (x, y), unless the last one says the
	/// same: its text in the next slot, its place first among the places
	/// (the others moved down one), its colour and time; the jump starting
	/// again at the newest, and the interface refreshed. The last one's
	/// slot before slot 0 is the thirteenth, which no message is put in.
	/// The colour is RGB555's white: the original asks jgl's IsRGB565
	/// (slot 0xb4), which answers 0.
	pub fn log_add(cx: &mut UiCx<'_>, id: WindowId, text: &[u8], x: i32, y: i32) {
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
		for k in (1..messages_kept as usize).rev() {
			g.message_x[k] = g.message_x[k - 1];
			g.message_y[k] = g.message_y[k - 1];
		}
		g.message_x[0] = x;
		let slot = g.next_message as usize;
		g.message_y[0] = y;
		civ3_io::cp1252::copy_bounded(&mut g.messages[slot].data_mut()[..0x100], text);
		let next = g.next_message as usize;
		g.message_from[next] = 0x80007fffu32 as i32;
		g.message_time[next] = milliseconds();
		g.next_message += 1;
		if g.next_message >= messages_kept {
			g.next_message = 0;
		}
		g.jump_at = 0;
		dispatch::refresh(cx, id);
	}

	/// (0x00554050) A chat's line of a network game (the game poll's kind
	/// chat): `text` in the next slot as it is, its player and time, and
	/// the interface refreshed; unlike MainGui::log_add it compares nothing
	/// and has no place. A line longer than its slot is cut to it, where
	/// the original's copy runs on into the next slot.
	pub fn log_add_chat(cx: &mut UiCx<'_>, id: WindowId, text: &[u8], player: i32) {
		let g = gui_mut(cx, id);
		let next = g.next_message as usize;
		g.messages[next].assign_truncated(text);
		g.message_from[next] = player;
		g.message_time[next] = milliseconds();
		g.next_message += 1;
		if g.next_message >= messages_kept {
			g.next_message = 0;
		}
		dispatch::refresh(cx, id);
	}

	/// (0x005541f0) The main screen centred on the place of the message
	/// the jump is at, the newest again past the twelfth or a place off the
	/// map, and the jump on to the next.
	pub fn log_jump(cx: &mut UiCx<'_>, id: WindowId) {
		let on_map = |cx: &UiCx<'_>| {
			let g = gui(cx, id);
			let (x, y) = (
				g.message_x[g.jump_at as usize],
				g.message_y[g.jump_at as usize],
			);
			let map = &cx.gs.scenario.map;
			x >= 0 && x < map.width && y >= 0 && y < map.height
		};
		if gui(cx, id).jump_at >= messages_kept {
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
			let screen = cx.ui.main_screen.id;
			MainScreen::center_on(cx, screen, x, y, 0, 0, 0);
		}
		gui_mut(cx, id).jump_at += 1;
	}

	/// (0x00558700) Its progress window stepped (ProgressWindow::step)
	/// where it shows.
	pub fn log_progress(cx: &mut UiCx<'_>, id: WindowId, step: u32, text: Option<&[u8]>) {
		if gui(cx, id).progress_open != 0 {
			let progress = gui(cx, id).progress.id;
			ProgressWindow::step(cx, progress, step as i32, text);
		}
	}

	/// (0x00558650) Its progress window opened (MainGui::open_progress) for
	/// `steps`: over the second of its `boxes` where `place` is 0, else (as
	/// all its callers pass 1) in the screen's middle, 200 by 24 pixels, its
	/// text in `font` (every caller passes none).
	pub fn log_begin_progress(
		cx: &mut UiCx<'_>,
		id: WindowId,
		steps: u32,
		place: i32,
		font: Option<DrawingFontRef>,
	) {
		let mut rect = UiRect::default();
		if place == 0 {
			let at = gui(cx, id).boxes[1];
			rect = UiRect {
				left: at[0],
				top: at[1],
				right: at[2] - at[0] + at[0],
				bottom: at[1] + 0x18,
			};
		} else if place == 1 {
			let top = screen_height(cx) / 2 - 0x18;
			let left = screen_width(cx) / 2 - 0x64;
			rect = UiRect {
				left,
				top,
				right: left + 0xc8,
				bottom: top + 0x18,
			};
		}
		MainGui::open_progress(cx, id, steps as i32, Some(&mut rect), font);
	}
}
