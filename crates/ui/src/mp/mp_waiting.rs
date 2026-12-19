//! The popup that a network game shows while it waits for its players:
//! its life, its drawing and its input. Its set-up, run and close are the
//! received messages' (`net`).

use civ3_base::FixedString;
use civ3_base::crt::format::{Arg, sprintf};
use civ3_base::crt::strings::write_decimal;
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::WindowId;
use civ3_game::labels;

use crate::controls::FlatButton;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::mp::{
	construct_sprite, destruct_sprite, draw_popup_frame, end, label, seconds_since, set_vtables,
	temp, temp_append, text_width,
};
use crate::mp_waiting::LinkLossWindow;
use crate::state::UiCx;

fn waiting<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut LinkLossWindow {
	cx.ui.windows.part_mut::<LinkLossWindow>(id)
}

fn vtables(cx: &mut UiCx<'_>, id: WindowId) {
	set_vtables(
		cx,
		id,
		civ3_base::vtable!(LINK_LOSS_WINDOW_VTABLE),
		civ3_base::vtable!(LINK_LOSS_WINDOW_SURFACE_VTABLE),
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

impl LinkLossWindow {
	/// The constructor (0x0047d800): its form's, its button's and its
	/// sprites', then its vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		let (button, sprites) = {
			let w = waiting(cx, id);
			(w.drop_button.id, w.drop_sprites)
		};
		FlatButton::construct(cx, button);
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
		FlatButton::destruct(cx, button);
		GraphicWindow::destruct(cx, id);
	}

	/// The popup drawn (slot 0x58): its frame, whom it waits on, cut to its
	/// width with "..." where it is wider, and the seconds left. Whom it
	/// waits on is written to a line of 0x104 bytes, where the original's
	/// frame has it; a line that would run past it (a player's name of
	/// nearly 0x104 bytes) is cut to it, which the cut to the width makes
	/// no difference to.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		let mut line = FixedString::<0x104>::new();
		draw_popup_frame(cx, id);
		let player = waiting(cx, id).player;
		if player == -1 {
			line.assign(&label(cx, labels::WAITING_FOR_PLAYERS));
		} else {
			// The label's text is the format, as the original's sprintf
			// takes it.
			let format = label(cx, labels::WAITING_ON_PLAYER);
			let name = cx.ui.net.record(player as u32).name.view().to_vec();
			let text = sprintf(&format, &[Arg::Int(player as u32), Arg::Text(Some(&name))]);
			line.assign_truncated(&text);
		}
		if let Some(phone) = &mut cx.ui.phone {
			phone.multiplayer.waiting = crate::labels::text(line.view());
		}
		// Cut to its width, a character at a time, with "..." after it.
		let ellipsis = civ3_base::literals::source::STR_ELLIPSIS;
		if text_width(cx, id, line.view()) > LinkLossWindow::LINE_WIDTH {
			let mut room = LinkLossWindow::LINE_WIDTH - text_width(cx, id, ellipsis);
			while text_width(cx, id, line.view()) > room {
				let last = line.size() - 1;
				line.data_mut()[last] = 0;
				room = LinkLossWindow::LINE_WIDTH - text_width(cx, id, ellipsis);
			}
			line.append(ellipsis);
		}
		Buffer::draw_wrapped_at(
			cx,
			surface,
			Some(line.view()),
			0xa,
			0xa,
			LinkLossWindow::LINE_WIDTH,
		);
		// The seconds left, which may be fewer than none: the time runs out
		// at the poll whose seconds reach it.
		let seconds = waiting(cx, id).seconds;
		write_decimal(cx.es.temp_str.data_mut(), LinkLossWindow::TIMEOUT - seconds);
		temp_append(cx, civ3_base::literals::source::STR_SPACE.get());
		let word = label(cx, labels::SECONDS);
		temp_append(cx, &word);
		let y = Buffer::baseline_height(cx, surface) as i32 + 0xe;
		let text = temp(cx);
		Buffer::draw_wrapped_at(cx, surface, Some(&text), 0xa, y, LinkLossWindow::LINE_WIDTH);
	}

	/// A key (slot 0x8c), which it ignores. 1.
	pub fn on_key() -> i32 {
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
			dispatch::redraw(cx, id);
		}
		let (seconds, player, button) = {
			let w = waiting(cx, id);
			(w.seconds, w.player, w.drop_button.id)
		};
		if seconds == LinkLossWindow::OFFER && player != -1 && Window::shown(cx, button) == 0 {
			dispatch::show(cx, button, 0);
		}
		if waiting(cx, id).seconds == LinkLossWindow::TIMEOUT {
			drop_player(cx, id);
			end(cx, id);
		}
		1
	}

	/// The deleting destructor (its vtable's slot 0): the destructor, and
	/// the storage freed where `flags` has 1. The same from its surface's
	/// vtable (0x00666e60, slot 0xc), the object 0x274 before the surface.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		LinkLossWindow::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		LinkLossWindow::delete_instance(cx, id, free);
	}
}

/// The static constructor of the global (0x0047d7d0), in the C runtime's
/// table of initialisers: the constructor, and atexit given the static
/// destructor (0x0047d7f0), whose result it returns.
pub fn mp_waiting_static_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.link_loss_window.id;
	LinkLossWindow::construct(cx, id);
	at_exit(cx, ExitDestroyer::LinkLossWindowStaticDestroy);
}

pub fn mp_waiting_static_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.link_loss_window.id;
	LinkLossWindow::destruct(cx, id);
}
