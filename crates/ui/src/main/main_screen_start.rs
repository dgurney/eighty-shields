//! The main screen at a game's start and in its turns: the intro movie,
//! the debug mode's start, the screen's fonts and messages set up for the
//! turns, and whether the screen player sees a unit, or a tile's units
//! hide it.

use civ3_base::FixedString;
use civ3_engine::audio::SoundWaveManager;
use civ3_engine::regions::WindowId;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::scenario::Scenario;
use civ3_game::state::{GameState, map};
use civ3_game::unit::{Unit, UnitRef};

use crate::controls::ui_styles::font_get;
use crate::dispatch;
use crate::engine::form::Form;
use crate::engine::graphics::movies::MoviePlayer;
use crate::engine::window::message_pump::pump_messages_idle;
use crate::main::main_screen_view::request_redraw;
use crate::main_screen::MainScreen;
use crate::state::UiCx;

mod source_literals {
	civ3_base::string!(pub str_intro_movie = b"Art\\Movies\\CivComplete.bik");
	civ3_base::string!(pub str_play_intro = b"PlayIntro");
}

fn screen<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a MainScreen {
	cx.ui.windows.part::<MainScreen>(id)
}

fn screen_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut MainScreen {
	cx.ui.windows.part_mut::<MainScreen>(id)
}

/// What the screen player sees of a tile: by its units, cities and other
/// means, and by air reconnaissance.
pub(crate) fn tile_seen(gs: &GameState, x: i32, y: i32) -> u32 {
	let t = &gs.tiles[map::tile_at(gs, x, y)];
	t.visible[0] | t.visible[1] | t.visible[2] | t.visible_by_recon
}

impl MainScreen {
	/// The intro movie, with the preferences' PlayIntro, but where a
	/// network game is to be joined: at 640 by 480 where the display takes
	/// the mode, else in the middle of the screen, the screen cleared
	/// before and after it. The movie's player and its path are the
	/// frame's, where the original has them.
	pub fn new_game(cx: &mut UiCx<'_>, id: WindowId) {
		if cx.ui.net.mp_join_pending != 0 {
			return;
		}
		if civ3_game::prefs::read_int(&mut cx.rules(), source_literals::str_play_intro.get(), 1, 0)
			!= 1
		{
			return;
		}
		let mut path = FixedString::<0x110>::new();
		let graphics = cx
			.es
			.window_graphics()
			.expect("the graphics object, which a game's screen has");
		let mut movie = MoviePlayer::new();
		movie.window = cx.es.jgl_state.graphsy_objects[graphics].window_handle();
		let source = Scenario::resolve(
			&mut cx.rules(),
			source_literals::str_intro_movie.get(),
			false,
		)
		.to_vec();
		path.assign(&source);
		pump_messages_idle(cx);
		Form::clear(cx, id, 0x8000_0000);
		if cx.es.jgl_state.graphsy_objects[graphics].switch_mode(0x280, 0x1e0) == 0 {
			let device = SoundWaveManager::direct_sound(cx.es);
			movie.play(cx, path.view(), 0, 0x3c, device);
			cx.es.jgl_state.graphsy_objects[graphics].restore_mode();
		} else {
			let height = cx.gs.scenario.screen_height;
			let width = cx.gs.scenario.screen_width;
			let device = SoundWaveManager::direct_sound(cx.es);
			movie.play(
				cx,
				path.view(),
				(width - 0x280) / 2,
				(height - 0x168) / 2,
				device,
			);
		}
		Form::clear(cx, id, 0x8000_0000);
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
		screen_mut(cx, id).animator.map_redraw = 1;
		let gui = screen(cx, id).main_gui.id;
		dispatch::refresh(cx, gui);
		let main = cx.ui.main_screen.id;
		let p = screen(cx, main).screen_player;
		cx.gs.players[p as usize].score = civ3_base::F32::new(0.0);
		let race = cx.gs.players[screen(cx, main).screen_player as usize].race;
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
	/// of 12; each message's font of 10 points and white, RGB555's, with
	/// the flag 0x80000000.
	pub fn start_turns(cx: &mut UiCx<'_>, id: WindowId) {
		MainScreen::scroll_to(cx, id, 0, 0, 0, 0);
		let city_font = font_get(cx, 0xa, 0);
		let map_font = font_get(cx, 0xc, 2);
		let s = screen_mut(cx, id);
		s.city_font_size = 0xa;
		s.map_font_size = 0xc;
		s.city_font = city_font;
		s.map_font = map_font;
		for k in 0..50 {
			let font = font_get(cx, 0xa, 0);
			let m = &mut screen_mut(cx, id).map_messages[k];
			m.flags = 0x8000_0000;
			m.back_color = -1;
			m.font = font;
			m.color = 0x8000_7fff;
		}
	}

	/// Whether the screen player sees the tile (x, y) (by its units, cities
	/// and other means, and by air reconnaissance) or owns `u`.
	pub fn watches_unit_at(&self, gs: &GameState, x: i32, y: i32, u: UnitRef) -> u8 {
		let seen = tile_seen(gs, x, y);
		let id = gs.players[self.screen_player as usize].id as u32;
		u8::from(seen & (1u32 << (id & 31)) != 0 || gs.units[u].owner == self.screen_player)
	}

	/// Whether the screen player does not see `u` (in a city, a transport,
	/// or out of sight), but in the debug mode and in contact bit 6
	/// [guess]. The debug mode's show-all hides nothing outside a network
	/// game. One in no transport or army shows, and one in an army that is
	/// in none; one in a transport, or in an army in one, does not.
	pub fn hides_unit(cx: &mut UiCx<'_>, id: WindowId, u: UnitRef) -> u8 {
		if !is_multiplayer(cx.gs) {
			if is_multiplayer(cx.gs) {
				cx.gs.game.debug_bits &= !0xc;
			}
			if cx.gs.game.debug_bits & 4 == 4 {
				return 0;
			}
		}
		let screen = screen(cx, id).screen_player;
		let owner = cx.gs.units[u].owner;
		if owner == screen {
			return 0;
		}
		if (cx.gs.players[screen as usize].contact[owner as usize] >> 6) & 1 != 0 {
			return 0;
		}
		if !Unit::is_visible_to(cx.gs, u, screen, 1) {
			return 1;
		}
		let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
		let m = &cx.gs.scenario.map;
		if x < 0 || x >= m.width || y < 0 || y >= m.height {
			return 1;
		}
		if cx.gs.tiles[map::tile_at(cx.gs, x, y)].has_city() {
			return 1;
		}
		if cx.gs.units[u].container == -1 {
			return 0;
		}
		let army = Unit::containing_army(cx.gs, u);
		if let Some(army) = army
			&& cx.gs.units[army].container == -1
		{
			return 0;
		}
		1
	}
}
