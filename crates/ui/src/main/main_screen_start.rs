//! The main screen at a game's start and in its turns: the intro movie,
//! the debug mode's start, the screen's fonts and messages set up for the
//! turns, and whether the screen player sees a unit, or a tile's units
//! hide it.

use civ3_base::FixedString;
use civ3_engine::regions::WindowId;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::scenario::Scenario;
use civ3_game::state::{GameState, map};
use civ3_game::unit::{Unit, UnitRef};

use crate::controls::ui_styles::font_get;
use crate::dispatch;
use crate::engine::form::GraphicWindow;
use crate::engine::graphics::movies::MoviePlayer;
use crate::engine::window::message_pump::do_all_tasks;
use crate::main::main_screen_view::request_redraw;
use crate::main_screen::Console;
use crate::state::UiCx;

mod source_literals {
	pub const STR_INTRO_MOVIE: &[u8] = b"Art\\Movies\\CivComplete.bik";
	pub const STR_PLAY_INTRO: &[u8] = b"PlayIntro";
}

fn screen<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a Console {
	cx.ui.windows.part::<Console>(id)
}

fn screen_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut Console {
	cx.ui.windows.part_mut::<Console>(id)
}

/// What the screen player sees of a tile: by its units, cities and other
/// means, and by air reconnaissance.
pub(crate) fn tile_seen(gs: &GameState, x: i32, y: i32) -> u32 {
	let tile = &gs.tiles[map::tile_at(gs, x, y)];
	tile.visible[0] | tile.visible[1] | tile.visible[2] | tile.visible_by_recon
}

impl Console {
	/// The intro movie, with the preferences' PlayIntro, but where a
	/// network game is to be joined: at 640 by 480 where the display takes
	/// the mode, else in the middle of the screen, the screen cleared
	/// before and after it. The movie's player and its path are the
	/// frame's, where the original has them.
	pub fn new_game(cx: &mut UiCx<'_>, id: WindowId) {
		if cx.ui.net.mp_join_pending != 0 {
			return;
		}
		if civ3_game::prefs::read_int(&mut cx.rules(), source_literals::STR_PLAY_INTRO, 1, 0) != 1 {
			return;
		}
		let graphics = cx
			.es
			.window_graphics()
			.expect("the graphics object, which a game's screen has");
		let mut movie = MoviePlayer::new();
		movie.window = cx.es.jgl_state.graphsy_objects[graphics].window_handle();
		let source =
			Scenario::resolve(&mut cx.rules(), source_literals::STR_INTRO_MOVIE, false).to_vec();
		let path = FixedString::<0x110>::from_text(&source);
		do_all_tasks(cx);
		GraphicWindow::fill(cx, id, 0x8000_0000);
		if cx.es.jgl_state.graphsy_objects[graphics].set_temporary_resolution(0x280, 0x1e0) == 0 {
			let _device = 0;
			movie.play(cx, path.view(), 0, 0x3c);
			cx.es.jgl_state.graphsy_objects[graphics].reset_temporary_resolution();
		} else {
			let height = cx.gs.scenario.screen_height;
			let width = cx.gs.scenario.screen_width;
			let _device = 0;
			movie.play(cx, path.view(), (width - 0x280) / 2, (height - 0x168) / 2);
		}
		GraphicWindow::fill(cx, id, 0x8000_0000);
		cx.es.key_swallowed = 0;
		movie.destruct();
	}

	/// The debug mode's show-all bit (4) toggled, its copy (8) set to it,
	/// neither in a network game; the map drawn anew; and the screen
	/// player's score and its civilization's names marked, each of the
	/// 0x28-byte names NUL-padded after the mark.
	pub fn debug_start(cx: &mut UiCx<'_>, id: WindowId) {
		let game = &mut cx.gs.game;
		game.debug_bits ^= 4;
		if is_multiplayer(cx.gs) {
			cx.gs.game.debug_bits &= !0xc;
		}
		let game = &mut cx.gs.game;
		if game.debug_bits & 4 == 4 {
			game.debug_bits |= 8;
		} else {
			game.debug_bits &= !8;
		}
		request_redraw(cx.ui);
		screen_mut(cx, id).render.map_redraw = 1;
		let gui = screen(cx, id).game_interface.id;
		dispatch::redraw(cx, gui);
		let main = cx.ui.console.id;
		let screen_data = screen(cx, main).screen_player;
		cx.gs.players[screen_data as usize].score = civ3_base::F32::new(0.0);
		let race = cx.gs.players[screen_data as usize].race;
		let civilization = &mut cx
			.gs
			.scenario
			.civilizations
			.as_mut()
			.expect("the scenario's civilizations")[race as usize];
		let debug = b"DEBUG";
		for name in [
			&mut civilization.name,
			&mut civilization.adjective,
			&mut civilization.noun,
		] {
			name.assign_n(debug, 0x27);
			name.data_mut()[0x27] = 0;
		}
	}

	/// The fonts and the map's messages set up for the turns: the view at
	/// the map's corner, the cities' boxes' font of 10 points and the map's
	/// of 12. Messages use 10-point white text without a shadow.
	pub fn start_turns(cx: &mut UiCx<'_>, id: WindowId) {
		Console::set_scroll_position(cx, id, 0, 0, 0);
		let city_font = font_get(cx, 0xa, 0);
		let map_font = font_get(cx, 0xc, 2);
		let screen = screen_mut(cx, id);
		screen.city_font_size = 0xa;
		screen.map_font_size = 0xc;
		screen.city_font = city_font;
		screen.map_font = map_font;
		for k in 0..50 {
			let font = font_get(cx, 0xa, 0);
			screen_mut(cx, id).console_messages[k].init(font);
		}
	}

	/// Whether the screen player sees the tile (x, y) (by its units, cities
	/// and other means, and by air reconnaissance) or owns `unit`.
	pub fn watches_unit_at(&self, gs: &GameState, x: i32, y: i32, unit: UnitRef) -> bool {
		let seen = tile_seen(gs, x, y);
		let id = gs.players[self.screen_player as usize].id as u32;
		seen & (1u32 << (id & 31)) != 0 || gs.units[unit].owner == self.screen_player
	}

	/// Whether the screen player does not see `unit` (in a city, a transport,
	/// or out of sight), but in the debug mode and in contact bit 6
	/// [guess]. The debug mode's show-all hides nothing outside a network
	/// game. One in no transport or army shows, and one in an army that is
	/// in none; one in a transport, or in an army in one, does not.
	pub fn hides_unit(cx: &mut UiCx<'_>, id: WindowId, unit: UnitRef) -> u8 {
		if !is_multiplayer(cx.gs) && cx.gs.game.debug_bits & 4 == 4 {
			return 0;
		}
		let screen = screen(cx, id).screen_player;
		let owner = cx.gs.units[unit].owner;
		if owner == screen {
			return 0;
		}
		if (cx.gs.players[screen as usize].contact[owner as usize] >> 6) & 1 != 0 {
			return 0;
		}
		if !Unit::is_visible_to(cx.gs, unit, screen, 1) {
			return 1;
		}
		let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		if !cx.gs.scenario.map.in_bounds(x, y) {
			return 1;
		}
		if cx.gs.tiles[map::tile_at(cx.gs, x, y)].has_city() {
			return 1;
		}
		if cx.gs.units[unit].container == -1 {
			return 0;
		}
		let army = Unit::containing_army(cx.gs, unit);
		if let Some(army) = army
			&& cx.gs.units[army].container == -1
		{
			return 0;
		}
		1
	}
}
