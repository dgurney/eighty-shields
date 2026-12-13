//! The popup that a join shows while the network layer connects to the
//! session: its life, set-up, the joins of a listed game and of an
//! address, its drawing and its input.

use civ3_base::crt::strings::write_decimal;
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::labels;

use crate::controls::FlatButton;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_show;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::mp::{
	construct_sprite, description_box_sprites, destruct_sprite, draw_popup_frame, end, label,
	seconds_since, set_images, set_vtables, temp, temp_append,
};
use crate::mp_joining::ConnectionWindow;
use crate::mp_setup_screen::NetSetupWindow;
use crate::net::layer;
use crate::state::UiCx;

fn joining<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut ConnectionWindow {
	cx.ui.windows.part_mut::<ConnectionWindow>(id)
}

fn vtables(cx: &mut UiCx<'_>, id: WindowId) {
	set_vtables(
		cx,
		id,
		civ3_base::vtable!(CONNECTION_WINDOW_VTABLE),
		civ3_base::vtable!(CONNECTION_WINDOW_SURFACE_VTABLE),
	);
}

/// The popup opened and its modal loop run.
fn open_and_run(cx: &mut UiCx<'_>, id: WindowId) {
	window_show(cx, id, 0);
	dispatch::set_modal(cx, id, 0, None, None);
}

impl ConnectionWindow {
	/// The constructor (0x0047ab10): its form's, its button's and its
	/// sprites', its vtables and no join tried.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		let (button, sprites) = {
			let j = joining(cx, id);
			(j.cancel_button.id, j.cancel_sprites)
		};
		FlatButton::construct(cx, button);
		for sprite in sprites {
			construct_sprite(cx, sprite);
		}
		vtables(cx, id);
		joining(cx, id).attempts = 0;
	}

	/// The destructor (0x0047abb0): its vtables, its sprites', its button's
	/// and its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		vtables(cx, id);
		let (button, sprites) = {
			let j = joining(cx, id);
			(j.cancel_button.id, j.cancel_sprites)
		};
		for sprite in sprites.into_iter().rev() {
			destruct_sprite(cx, sprite);
		}
		FlatButton::destruct(cx, button);
		GraphicWindow::destruct(cx, id);
	}

	/// The set-up (0x0047ac50): its window, centred on the screen over the
	/// main screen; the cancel button's images from the Civilopedia's
	/// description box, the button "Cancel" below the text; the clock
	/// started, connected until it is not and nothing cancelled.
	pub fn initialize(cx: &mut UiCx<'_>, id: WindowId) {
		const WIDTH: i32 = 400;
		const HEIGHT: i32 = 200;
		let top = (cx.gs.scenario.screen_height - HEIGHT) / 2;
		let left = (cx.gs.scenario.screen_width - WIDTH) / 2;
		let mut rect = UiRect {
			left,
			top,
			right: left + WIDTH,
			bottom: top + HEIGHT,
		};
		joining(cx, id).rect = rect;
		let main = cx.ui.console.id;
		GraphicWindow::set_rect(
			cx,
			id,
			Some(&mut rect),
			None,
			0x1000020,
			Some(main),
			None,
			None,
		);
		joining(cx, id).rect = rect;
		// The pictures' surface, in the frame as the original's.
		let mut surface = Buffer::new(cx);
		let (button, sprites) = {
			let j = joining(cx, id);
			(j.cancel_button.id, j.cancel_sprites)
		};
		description_box_sprites(cx, &mut surface, sprites);
		let (w, h) = {
			let image = &cx.es.sprites[sprites[0].0];
			(image.width, image.height)
		};
		let text = label(cx, labels::CANCEL);
		FlatButton::create_button(
			cx,
			button,
			Some(&text),
			0,
			(WIDTH - w) / 2,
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
			.part_mut::<GraphicWindow>(button)
			.surface
			.set_font(es, font, None, None, None);
		dispatch::redraw(cx, button);
		dispatch::hide(cx, button);
		dispatch::show(cx, button, 0);
		let j = joining(cx, id);
		j.seconds = 0;
		j.started = civ3_core::timer::milliseconds();
		j.connected = 1;
		j.cancelled = 0;
		surface.destruct(cx);
	}

	/// The join of the lobby's game `game` (0x0047ae40), as `player`: the
	/// players' records cleared, the network layer's join started, and the
	/// popup set up and run. Whether it connected.
	pub fn run_listed(cx: &mut UiCx<'_>, id: WindowId, player: &[u8], game: i32) -> u8 {
		NetSetupWindow::initialize_players(cx);
		let connect = layer::join_game_by_index(cx, player, game, 0) as i32;
		joining(cx, id).connect = connect;
		ConnectionWindow::initialize(cx, id);
		open_and_run(cx, id);
		joining(cx, id).connected
	}

	/// The join of the session at the IPv4 address `ip` (0x0047afa0, its
	/// bytes in order from the lowest), as `player`: the same, with the
	/// joins tried; a join that neither connected nor was cancelled is
	/// called off and tried again (through the global, 0x0047b018), a
	/// cancelled one called off (0x0047af62). Whether it connected.
	pub fn run_address(cx: &mut UiCx<'_>, id: WindowId, player: &[u8], ip: u32) -> u8 {
		NetSetupWindow::initialize_players(cx);
		let attempts = joining(cx, id).attempts;
		let connect = layer::join_game_by_ip(cx, player, ip, 0, attempts) as i32;
		let j = joining(cx, id);
		j.connect = connect;
		j.attempts += 1;
		ConnectionWindow::initialize(cx, id);
		open_and_run(cx, id);
		let (connected, cancelled) = {
			let j = joining(cx, id);
			(j.connected, j.cancelled)
		};
		if connected == 0 && cancelled == 0 {
			layer::cancel_connect(cx);
			let again = cx.ui.connection_window.id;
			let connected = ConnectionWindow::run_address(cx, again, player, ip);
			joining(cx, id).connected = connected;
			return connected;
		}
		if cancelled != 0 {
			layer::cancel_connect(cx);
		}
		joining(cx, id).connected
	}

	/// The popup drawn (slot 0x58): its frame, its text and the seconds
	/// left.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		draw_popup_frame(cx, id);
		let line = label(cx, labels::CONNECTING_TO_GAME);
		let mut buffer = civ3_base::FixedString::<0x104>::new();
		buffer.assign(&line);
		Buffer::draw_wrapped_at(cx, surface, Some(buffer.view()), 0xa, 0xa, 0x17c);
		// Fewer than none until the next poll ends the wait.
		let seconds = joining(cx, id).seconds;
		write_decimal(
			cx.es.temp_str.data_mut(),
			ConnectionWindow::TIMEOUT - seconds,
		);
		temp_append(cx, civ3_base::literals::source::STR_SPACE.get());
		let word = label(cx, labels::SECONDS);
		temp_append(cx, &word);
		let y = Buffer::baseline_height(cx, surface) as i32 * 2 + 0xe;
		let text = temp(cx);
		Buffer::draw_wrapped_at(cx, surface, Some(&text), 0xa, y, 0x17c);
	}

	/// A key (slot 0x8c): ESC cancels. 1.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> i32 {
		if key == 0x1b {
			let j = joining(cx, id);
			j.connected = 0;
			j.cancelled = 1;
			end(cx, id);
		}
		1
	}

	/// A button's press (slot 0xd4): the popup ended, cancelled where it is
	/// the cancel button's (0).
	pub fn on_button(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		if button == 0 {
			let j = joining(cx, id);
			j.connected = 0;
			j.cancelled = 1;
		}
		end(cx, id);
	}

	/// A poll (slot 0x118): the seconds counted and drawn when they change;
	/// the popup closed, not connected, once the time is up or the connect
	/// failed, and connected once it did; then the network layer asked
	/// again while the connect goes on. 1.
	pub fn poll(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		let started = joining(cx, id).started;
		if seconds_since(started) != joining(cx, id).seconds {
			joining(cx, id).seconds = seconds_since(started);
			dispatch::redraw(cx, id);
		}
		let timed_out = joining(cx, id).seconds == ConnectionWindow::TIMEOUT;
		let connect = joining(cx, id).connect;
		if timed_out || connect <= 0 {
			if timed_out || connect < 0 {
				joining(cx, id).connected = 0;
			}
			end(cx, id);
		}
		if joining(cx, id).connect > 0 {
			let connect = layer::join_complete(cx) as i32;
			joining(cx, id).connect = connect;
		}
		1
	}

	/// The deleting destructor (its vtable's slot 0): the destructor, and
	/// the storage freed where `flags` has 1. The same from its surface's
	/// vtable (0x00666b3c, slot 0xc), the object 0x274 before the surface.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		ConnectionWindow::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		ConnectionWindow::delete_instance(cx, id, free);
	}
}

/// The static constructor of the global (0x0047aae0), in the C runtime's
/// table of initialisers: the constructor, and atexit given the static
/// destructor (0x0047ab00), whose result it returns.
pub fn mp_joining_static_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.connection_window.id;
	ConnectionWindow::construct(cx, id);
	at_exit(cx, ExitDestroyer::ConnectionWindowStaticDestroy);
}

pub fn mp_joining_static_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.connection_window.id;
	ConnectionWindow::destruct(cx, id);
}
