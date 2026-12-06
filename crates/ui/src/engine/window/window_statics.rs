//! The window system's static objects made at the start (the event sink
//! and the pending and screen surfaces) and their guarded exit
//! destructors.
//!
//! The interface's static objects' exit destructors need the interface's
//! state, so they register with the interface's list of them
//! (`InterfaceState::exit_destroyers`), as the engine's and the game's
//! register with theirs, and `run_exit_destroyers` runs them last first.

use civ3_engine::pcx::Surface;

use crate::engine::form::SurfaceAt;
use crate::state::UiCx;

/// An exit destructor of one of the interface's static objects, by its
/// original function, which its start-up registers with atexit.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ExitDestroyer {
	engine_destruct_surface_a,
	engine_destruct_surface_b,
	debug_window_destroy,
	engine_cursor_sprite_destroy,
	/// One of the interface's art statics (`art::art_statics`).
	art(crate::art::art_statics::ArtStatic),
	/// One of the screens' statics (`screens::screen_statics`).
	screen(crate::screens::screen_statics::ScreenStatic),
	font_table_static_destroy,
	file_browser_folder_icon_destroy,
	file_browser_file_icon_destroy,
	file_browser_up_icon_destroy,
	city_form_static_destroy,
	luxury_list_static_destroy,
	governor_static_destroy,
	tech_tree_static_destruct,
	aerial_view_static_destruct,
	gamespy_connecting_static_destroy,
	gamespy_staging_static_destroy,
	mp_filters_static_destroy,
	mp_joining_static_destroy,
	mp_lobby_static_destroy,
	mp_waiting_static_destroy,
	mp_session_static_destroy,
	mp_empty_static_destroy,
	mp_player_records_static_destroy,
	mp_session_game_destroy,
	advisor_words_destroy,
	cursor_sprites_destroy,
	citizen_art_destroy,
	victory_status_destroy,
	preferences_destroy,
	/// The network layer's queue of received messages (0x0049b060).
	received_destroy,
	/// The network layer's list of the hosts found (0x0049b480).
	hosts_destroy,
}

impl ExitDestroyer {
	pub fn call(self, cx: &mut UiCx<'_>) {
		match self {
			ExitDestroyer::engine_destruct_surface_a => engine_destruct_surface_a(cx),
			ExitDestroyer::engine_destruct_surface_b => engine_destruct_surface_b(cx),
			ExitDestroyer::debug_window_destroy => {
				crate::engine::window::debug_window::debug_window_destroy(cx)
			}
			ExitDestroyer::engine_cursor_sprite_destroy => {
				crate::engine::engine_start::engine_cursor_sprite_destroy(cx)
			}
			ExitDestroyer::art(art) => {
				art.destroy(cx);
			}
			ExitDestroyer::screen(screen) => screen.destroy(cx),
			ExitDestroyer::font_table_static_destroy => {
				crate::art::interface_art::font_table_static_destroy(cx)
			}
			ExitDestroyer::file_browser_folder_icon_destroy => {
				crate::controls::file_browser_setup::file_browser_folder_icon_destroy(cx);
			}
			ExitDestroyer::file_browser_file_icon_destroy => {
				crate::controls::file_browser_setup::file_browser_file_icon_destroy(cx);
			}
			ExitDestroyer::file_browser_up_icon_destroy => {
				crate::controls::file_browser_setup::file_browser_up_icon_destroy(cx);
			}
			ExitDestroyer::city_form_static_destroy => {
				crate::city::city_form_life::city_form_static_destroy(cx);
			}
			ExitDestroyer::luxury_list_static_destroy => {
				crate::city::city_form_methods::luxury_list_static_destroy(cx);
			}
			ExitDestroyer::governor_static_destroy => {
				crate::city::governor::governor_static_destroy(cx);
			}
			ExitDestroyer::tech_tree_static_destruct => {
				crate::screens::screen_statics::tech_tree_static_destruct(cx);
			}
			ExitDestroyer::aerial_view_static_destruct => {
				crate::city::aerial_view::aerial_view_static_destruct(cx);
			}
			ExitDestroyer::gamespy_connecting_static_destroy => {
				crate::mp::gamespy_connecting::gamespy_connecting_static_destroy(cx);
			}
			ExitDestroyer::gamespy_staging_static_destroy => {
				crate::mp::gamespy_staging::gamespy_staging_static_destroy(cx);
			}
			ExitDestroyer::mp_filters_static_destroy => {
				crate::mp::mp_filters::mp_filters_static_destroy(cx);
			}
			ExitDestroyer::mp_joining_static_destroy => {
				crate::mp::mp_joining::mp_joining_static_destroy(cx);
			}
			ExitDestroyer::mp_lobby_static_destroy => {
				crate::mp::mp_lobby::mp_lobby_static_destroy(cx)
			}
			ExitDestroyer::mp_waiting_static_destroy => {
				crate::mp::mp_waiting::mp_waiting_static_destroy(cx);
			}
			ExitDestroyer::mp_session_static_destroy => {
				crate::mp::mp_setup_session::mp_session_static_destroy(cx);
			}
			ExitDestroyer::mp_empty_static_destroy => {
				crate::mp::mp_setup_session::mp_empty_static_destroy(cx);
			}
			ExitDestroyer::mp_player_records_static_destroy => {
				crate::mp::mp_setup_session::mp_player_records_static_destroy(cx);
			}
			ExitDestroyer::mp_session_game_destroy => {
				crate::mp::mp_lobby::mp_session_game_destroy(cx)
			}
			ExitDestroyer::advisor_words_destroy => {
				crate::screens::interface_statics::advisor_words_destroy(cx);
			}
			ExitDestroyer::cursor_sprites_destroy => {
				crate::screens::interface_statics::cursor_sprites_destroy(cx);
			}
			ExitDestroyer::citizen_art_destroy => {
				crate::screens::interface_statics::citizen_art_destroy(cx);
			}
			ExitDestroyer::victory_status_destroy => {
				crate::screens::interface_statics::victory_status_destroy(cx);
			}
			ExitDestroyer::preferences_destroy => {
				crate::screens::interface_statics::preferences_destroy(cx);
			}
			ExitDestroyer::received_destroy => crate::net::layer_state::received_destroy(cx),
			ExitDestroyer::hosts_destroy => crate::net::layer_state::hosts_destroy(cx),
		}
	}
}

/// atexit(destroy) of an interface static: its 0.
pub fn at_exit(cx: &mut UiCx<'_>, destroy: ExitDestroyer) -> u32 {
	cx.ui.exit_destroyers.push(destroy);
	0
}

/// The interface statics' exit destructors run, the last registered first.
pub fn run_exit_destroyers(cx: &mut UiCx<'_>) {
	while let Some(destroy) = cx.ui.exit_destroyers.pop() {
		destroy.call(cx);
	}
}

/// The exit's destruction of the surface (the guard's `flag`), once.
fn destroy(cx: &mut UiCx<'_>, flag: u8, surface: SurfaceAt) {
	let guards = cx.ui.window_static_guards;
	if guards & flag == 0 {
		cx.ui.window_static_guards = guards | flag;
		cx.with_surface(surface, |calls, s| s.destruct(calls));
	}
}

/// The window's event sink constructed: its class.
pub fn engine_init_hook(cx: &mut UiCx<'_>) -> u32 {
	cx.ui.window_jgl_hook = civ3_base::vtable!(window_jgl_hook_vtable);
	0
}

/// The pending surface (the software cursor's background) constructed.
pub fn engine_construct_surface_a(cx: &mut UiCx<'_>) -> Option<SurfaceAt> {
	let pending = cx.ui.window_pending_surface;
	cx.engine(|calls, _| {
		let surface = Surface::new(calls);
		civ3_engine::pcx::SurfaceOwner::es(calls).surfaces[pending] = surface;
	});
	Some(SurfaceAt::Engine(pending))
}

/// The screen surface constructed.
pub fn engine_construct_surface_b(cx: &mut UiCx<'_>) -> Option<SurfaceAt> {
	let screen = cx.ui.window_screen_surface;
	cx.engine(|calls, _| {
		let surface = Surface::new(calls);
		civ3_engine::pcx::SurfaceOwner::es(calls).surfaces[screen] = surface;
	});
	Some(SurfaceAt::Engine(screen))
}

pub fn engine_register_surface_a(cx: &mut UiCx<'_>) -> u32 {
	at_exit(cx, ExitDestroyer::engine_destruct_surface_a)
}

pub fn engine_register_surface_b(cx: &mut UiCx<'_>) -> u32 {
	at_exit(cx, ExitDestroyer::engine_destruct_surface_b)
}

pub fn engine_init_surface_a(cx: &mut UiCx<'_>) -> u32 {
	engine_construct_surface_a(cx);
	engine_register_surface_a(cx)
}

pub fn engine_init_surface_b(cx: &mut UiCx<'_>) -> u32 {
	engine_construct_surface_b(cx);
	engine_register_surface_b(cx)
}

pub fn engine_destruct_surface_a(cx: &mut UiCx<'_>) {
	let pending = SurfaceAt::Engine(cx.ui.window_pending_surface);
	destroy(cx, 1, pending);
}

pub fn engine_destruct_surface_b(cx: &mut UiCx<'_>) {
	let screen = SurfaceAt::Engine(cx.ui.window_screen_surface);
	destroy(cx, 2, screen);
}

/// Whether the exit has destroyed the screen's surface (its guard's bit).
pub fn screen_surface_ended(cx: &UiCx<'_>) -> bool {
	cx.ui.window_static_guards & 2 != 0
}
