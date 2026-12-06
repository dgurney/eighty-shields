//! The popup that a network game shows while it waits for its players:
//! its life, its drawing and its input. Its set-up, run and close are the
//! received messages' (`net`).

use civ3_base::FixedString;
use civ3_base::crt::format::{Arg, sprintf};
use civ3_base::crt::strings::write_decimal;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::WindowId;
use civ3_game::labels;

use crate::controls::Button;
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::mp::{
	construct_sprite, destruct_sprite, draw_popup_frame, end, label, seconds_since, set_vtables,
	temp, temp_append, text_width,
};
use crate::mp_waiting::MpWaiting;
use crate::state::UiCx;

fn waiting<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut MpWaiting {
	cx.ui.windows.part_mut::<MpWaiting>(id)
}

fn vtables(cx: &mut UiCx<'_>, id: WindowId) {
	set_vtables(
		cx,
		id,
		civ3_base::vtable!(mp_waiting_vtable),
		civ3_base::vtable!(mp_waiting_surface_vtable),
	);
}

/// The player it waits on dropped: that one, or the screen's where it
/// waits for all.
fn drop_player(cx: &mut UiCx<'_>, id: WindowId) {
	let player = match waiting(cx, id).player {
		-1 => cx.ui.screen_player(),
		player => player,
	};
	crate::net::senders::send_drop_player(cx, player);
}

impl MpWaiting {
	/// The constructor (0x0047d800): its form's, its button's and its
	/// sprites', then its vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		let (button, sprites) = {
			let w = waiting(cx, id);
			(w.drop_button.id, w.drop_sprites)
		};
		Button::construct(cx, button);
		for sprite in sprites {
			construct_sprite(cx, sprite);
		}
		vtables(cx, id);
	}

	/// The destructor (0x0047d8a0): its vtables, its sprites', its button's
	/// and its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		vtables(cx, id);
		let (button, sprites) = {
			let w = waiting(cx, id);
			(w.drop_button.id, w.drop_sprites)
		};
		for sprite in sprites.into_iter().rev() {
			destruct_sprite(cx, sprite);
		}
		Button::destruct(cx, button);
		Form::destruct(cx, id);
	}

	/// The popup drawn (slot 0x58): its frame, whom it waits on, cut to its
	/// width with "..." where it is wider, and the seconds left. Whom it
	/// waits on is written to a line of 0x104 bytes, where the original's
	/// frame has it; a line that would run past it (a player's name of
	/// nearly 0x104 bytes) is cut to it, which the cut to the width makes
	/// no difference to.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		let mut line = FixedString::<0x104>::new();
		draw_popup_frame(cx, id);
		let player = waiting(cx, id).player;
		if player == -1 {
			line.assign(&label(cx, labels::waiting_for_players));
		} else {
			// The label's text is the format, as the original's sprintf
			// takes it.
			let format = label(cx, labels::waiting_on_player);
			let name = cx.ui.net.record(player as u32).name.view().to_vec();
			let text = sprintf(&format, &[Arg::Int(player as u32), Arg::Text(Some(&name))]);
			line.assign_truncated(&text);
		}
		// Cut to its width, a character at a time, with "..." after it.
		let ellipsis = civ3_base::literals::source::str_ellipsis.get();
		if text_width(cx, id, line.view()) > MpWaiting::line_width {
			let mut room = MpWaiting::line_width - text_width(cx, id, ellipsis);
			while text_width(cx, id, line.view()) > room {
				let last = line.size() - 1;
				line.data_mut()[last] = 0;
				room = MpWaiting::line_width - text_width(cx, id, ellipsis);
			}
			line.append(ellipsis);
		}
		Surface::draw_wrapped_at(
			cx,
			surface,
			Some(line.view()),
			0xa,
			0xa,
			MpWaiting::line_width,
		);
		// The seconds left, which may be fewer than none: the time runs out
		// at the poll whose seconds reach it.
		let seconds = waiting(cx, id).seconds;
		write_decimal(cx.es.temp_str.data_mut(), MpWaiting::timeout - seconds);
		temp_append(cx, civ3_base::literals::source::str_space.get());
		let word = label(cx, labels::seconds);
		temp_append(cx, &word);
		let y = Surface::baseline_height(cx, surface) as i32 + 0xe;
		let text = temp(cx);
		Surface::draw_wrapped_at(cx, surface, Some(&text), 0xa, y, MpWaiting::line_width);
	}

	/// A key (slot 0x8c), which it ignores. 1.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, unused: i32, key: i32) -> i32 {
		1
	}

	/// A button's press (slot 0xd4): the drop button's (0) drops the
	/// player; any ends the popup.
	pub fn on_button(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		if button == 0 {
			drop_player(cx, id);
		}
		end(cx, id);
	}

	/// A poll (slot 0x118): the network game's poll, the seconds counted and
	/// drawn when they change, the drop button shown after half a minute
	/// where it waits on one player, and the player dropped and the popup
	/// ended at a minute. 1.
	pub fn poll(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		crate::net::poll::poll(cx);
		let started = waiting(cx, id).started;
		if seconds_since(started) != waiting(cx, id).seconds {
			waiting(cx, id).seconds = seconds_since(started);
			dispatch::refresh(cx, id);
		}
		let (seconds, player, button) = {
			let w = waiting(cx, id);
			(w.seconds, w.player, w.drop_button.id)
		};
		if seconds == MpWaiting::offer && player != -1 && Window::shown(cx, button) == 0 {
			dispatch::open(cx, button, 0);
		}
		if waiting(cx, id).seconds == MpWaiting::timeout {
			drop_player(cx, id);
			end(cx, id);
		}
		1
	}

	/// The deleting destructor (its vtable's slot 0): the destructor, and
	/// the storage freed where `flags` has 1. The same from its surface's
	/// vtable (0x00666e60, slot 0xc), the object 0x274 before the surface.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		MpWaiting::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		MpWaiting::delete_instance(cx, id, flags);
	}
}

/// The static constructor of the global (0x0047d7d0), in the C runtime's
/// table of initialisers: the constructor, and atexit given the static
/// destructor (0x0047d7f0), whose result it returns.
pub fn mp_waiting_static_initialize(cx: &mut UiCx<'_>) -> i32 {
	let id = cx.ui.mp_wait_dialog.id;
	MpWaiting::construct(cx, id);
	at_exit(cx, ExitDestroyer::mp_waiting_static_destroy) as i32
}

pub fn mp_waiting_static_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.mp_wait_dialog.id;
	MpWaiting::destruct(cx, id);
}
