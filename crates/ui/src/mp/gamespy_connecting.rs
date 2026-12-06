//! The popup that the lobby shows while it connects to GameSpy, its life,
//! set-up, run, the connect's callback, its drawing and its input.

use civ3_base::crt::strings::write_decimal;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::labels;

use crate::controls::Button;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_open;
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::gamespy_connecting::GamespyConnecting;
use crate::libs::gamespy::{self, ConnectCallback};
use crate::mp::{
	construct_sprite, description_box_sprites, destruct_sprite, draw_popup_frame, end, label,
	seconds_since, set_images, set_vtables, temp, temp_append,
};
use crate::state::UiCx;

civ3_base::string!(str_gamespy_connect_failed = b"***Error: Connect Failed\n");

fn connecting<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut GamespyConnecting {
	cx.ui.windows.part_mut::<GamespyConnecting>(id)
}

fn vtables(cx: &mut UiCx<'_>, id: WindowId) {
	set_vtables(
		cx,
		id,
		civ3_base::vtable!(gamespy_connecting_vtable),
		civ3_base::vtable!(gamespy_connecting_surface_vtable),
	);
}

impl GamespyConnecting {
	/// The constructor (0x0053a160): its form's, its button's and its
	/// sprites', then its vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		let (button, sprites) = {
			let c = connecting(cx, id);
			(c.cancel_button.id, c.cancel_sprites)
		};
		Button::construct(cx, button);
		for sprite in sprites {
			construct_sprite(cx, sprite);
		}
		vtables(cx, id);
	}

	/// The destructor (0x0053a200): its vtables, its sprites', its button's
	/// and its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		vtables(cx, id);
		let (button, sprites) = {
			let c = connecting(cx, id);
			(c.cancel_button.id, c.cancel_sprites)
		};
		for sprite in sprites.into_iter().rev() {
			destruct_sprite(cx, sprite);
		}
		Button::destruct(cx, button);
		Form::destruct(cx, id);
	}

	/// The set-up (0x0053a2a0): its window, centred on the screen over the
	/// main screen; the cancel button's images from the Civilopedia's
	/// description box, the button "Cancel" below the text; and the clock
	/// started, nothing answered yet.
	pub fn setup(cx: &mut UiCx<'_>, id: WindowId) {
		const width: i32 = 400;
		const height: i32 = 200;
		let top = (cx.gs.scenario.screen_height - height) / 2;
		let left = (cx.gs.scenario.screen_width - width) / 2;
		let mut rect = UiRect {
			left,
			top,
			right: left + width,
			bottom: top + height,
		};
		connecting(cx, id).rect = rect;
		let main = cx.ui.main_screen.id;
		Form::set_rect(
			cx,
			id,
			Some(&mut rect),
			None,
			0x1000020,
			Some(main),
			None,
			None,
		);
		connecting(cx, id).rect = rect;
		// The pictures' surface, in the frame as the original's.
		let mut surface = Surface::new(cx);
		let (button, sprites) = {
			let c = connecting(cx, id);
			(c.cancel_button.id, c.cancel_sprites)
		};
		description_box_sprites(cx, &mut surface, sprites);
		let (w, h) = {
			let image = &cx.es.sprites[sprites[0].0];
			(image.width, image.height)
		};
		let text = label(cx, labels::cancel);
		Button::create_button(
			cx,
			button,
			Some(&text),
			0,
			(width - w) / 2,
			0xbe - h,
			w,
			h,
			Some(id),
			0,
		);
		set_images(cx, button, sprites.map(|s| s.0));
		let font = font_get(cx, 0xe, 0);
		let es = &*cx.es;
		cx.ui
			.windows
			.part_mut::<Form>(button)
			.surface
			.set_font(es, font, None, None, None);
		dispatch::refresh(cx, button);
		dispatch::close(cx, button);
		dispatch::open(cx, button, 0);
		let c = connecting(cx, id);
		c.seconds = 0;
		c.started = civ3_core::timer::milliseconds();
		c.connected = 1;
		c.answered = 0;
		surface.destruct(cx);
	}

	/// The connect run (0x0053a490), from the lobby with the player's
	/// `nick`: the popup set up, the peer's connect started
	/// (gamespy_connecting_answer its callback), and the popup opened and
	/// run unless the callback came already. Whether it connected.
	pub fn run_screen(cx: &mut UiCx<'_>, id: WindowId, nick: &[u8]) -> u8 {
		GamespyConnecting::setup(cx, id);
		// The dropped SDK's connect never calls the nick's error callback
		// (0x0053a580), so none is passed.
		let peer = cx.ui.gamespy_peer;
		gamespy::peer_connect(
			cx,
			peer,
			nick,
			0,
			0,
			Some(ConnectCallback::gamespy_connecting_answer),
			0,
			0,
		);
		if connecting(cx, id).answered == 0 {
			window_open(cx, id, 0);
			dispatch::run(cx, id, 0, None, None);
		}
		connecting(cx, id).connected
	}

	/// The popup drawn (slot 0x58): its frame, its text and the seconds
	/// left.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		draw_popup_frame(cx, id);
		let line = label(cx, labels::connecting_to_gamespy);
		let mut buffer = civ3_base::FixedString::<0x104>::new();
		buffer.assign(&line);
		Surface::draw_wrapped_at(cx, surface, Some(buffer.view()), 0xa, 0xa, 0x17c);
		// Fewer than none until the next poll ends the wait.
		let seconds = connecting(cx, id).seconds;
		write_decimal(
			cx.es.temp_str.data_mut(),
			GamespyConnecting::timeout - seconds,
		);
		temp_append(cx, civ3_base::literals::source::str_space.get());
		let word = label(cx, labels::seconds);
		temp_append(cx, &word);
		let y = Surface::baseline_height(cx, surface) as i32 * 2 + 0xe;
		let text = temp(cx);
		Surface::draw_wrapped_at(cx, surface, Some(&text), 0xa, y, 0x17c);
	}

	/// A key (slot 0x8c): ESC cancels. 1.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, unused: i32, key: i32) -> i32 {
		if key == 0x1b {
			connecting(cx, id).connected = 0;
			end(cx, id);
		}
		1
	}

	/// A button's press (slot 0xd4): the popup ended, cancelled where it is
	/// the cancel button's (0).
	pub fn on_button(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		if button == 0 {
			connecting(cx, id).connected = 0;
		}
		end(cx, id);
	}

	/// A poll (slot 0x118): the peer's think, the seconds counted and drawn
	/// when they change, and the popup closed once the peer is connected or
	/// the time is up. 1.
	pub fn poll(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		let peer = cx.ui.gamespy_peer;
		if peer != 0 {
			gamespy::peer_think(cx, peer);
		}
		let started = connecting(cx, id).started;
		if seconds_since(started) != connecting(cx, id).seconds {
			connecting(cx, id).seconds = seconds_since(started);
			dispatch::refresh(cx, id);
		}
		let peer = cx.ui.gamespy_peer;
		if peer != 0 && gamespy::peer_is_connected(cx, peer) != 0 {
			connecting(cx, id).connected = 1;
			end(cx, id);
		} else if connecting(cx, id).seconds >= GamespyConnecting::timeout {
			connecting(cx, id).connected = 0;
			if Window::shown(cx, id) != 0 {
				end(cx, id);
			}
		}
		1
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: the destructor, and the
	/// storage freed where `flags` has 1.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		GamespyConnecting::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same from its surface.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		GamespyConnecting::delete_instance(cx, id, flags);
	}
}

/// The connect's callback (0x0053a4f0), whose `peer` and `param` it does
/// not read: the answer kept, and the popup closed and its modal loop
/// left. The dropped peer is never connected, so the original's copy of
/// its nick is left out.
pub fn gamespy_connecting_answer(cx: &mut UiCx<'_>, peer: u32, success: i32, param: u32) {
	let id = cx.ui.gamespy_connecting.id;
	connecting(cx, id).success = success;
	if success == 0 {
		civ3_core::process::debug_output(str_gamespy_connect_failed.get());
	}
	let connecting_peer = cx.ui.gamespy_peer;
	if connecting_peer != 0 {
		gamespy::peer_is_connected(cx, connecting_peer);
	}
	let c = connecting(cx, id);
	c.answered = 1;
	c.connected = u8::from(c.success == 1);
	end(cx, id);
}

/// The global's static constructor (0x0053a130): the constructor, and
/// atexit given its destructor (0x0053a150), whose result it returns.
pub fn gamespy_connecting_static_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.gamespy_connecting.id;
	GamespyConnecting::construct(cx, id);
	at_exit(cx, ExitDestroyer::gamespy_connecting_static_destroy)
}

pub fn gamespy_connecting_static_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.gamespy_connecting.id;
	GamespyConnecting::destruct(cx, id);
}
