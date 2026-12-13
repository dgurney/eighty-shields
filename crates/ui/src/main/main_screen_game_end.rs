//! The main screen's end of a game, the Retire command's question and the
//! victory movies.

use civ3_base::FixedString;
use civ3_engine::audio::Sound;
use civ3_engine::regions::WindowId;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::scenario::Scenario;

use crate::dispatch;
use crate::engine::form::GraphicWindow;
use crate::engine::graphics::movies::MoviePlayer;
use crate::engine::window::message_pump::do_all_tasks;
use crate::main::main_screen::frame_popup;
use crate::main_screen::Console;
use crate::popup::GamePopup;
use crate::state::UiCx;

mod source_literals {
	pub const STR_RACE_MOVIE: &[u8] = b"Art\\Movies\\race.bik";
	pub const STR_REALLY_RETIRE: &[u8] = b"REALLYRETIRE";
	pub const STR_VICTORY_MOVIE_FILE: &[u8] = b"Art\\Movies\\victory_movie.bik";
}

impl Console {
	/// The Retire command: REALLYRETIRE asked on a popup on the stack, and
	/// where the player agrees the game ended in a retirement
	/// (civ3::victory::retire). The screen is the main screen, which the
	/// retirement reaches through the rules' interface.
	pub fn retire(cx: &mut UiCx<'_>) {
		// The retirement runs while the popup, a local of the frame, is
		// still there: its destructor comes at the frame's end.
		frame_popup(cx, |cx, popup| {
			let script = cx.ui.script_path.view().to_vec();
			// The game popup's own slot, called explicitly.
			GamePopup::start_popup(
				cx,
				popup,
				&script,
				source_literals::STR_REALLY_RETIRE,
				-1,
				None,
				0,
				None,
			);
			if crate::popup::BasePopup::exec(cx, popup, 0, None) != 0 {
				civ3_game::victory_end::retire(&mut cx.rules());
			}
		});
	}

	/// Console::playEnd switches to 640 by 480 if available. Otherwise the
	/// movie is centered in the current display mode.
	pub fn play_end(cx: &mut UiCx<'_>, id: WindowId, space_race: u8) {
		civ3_game::audio_policy::unload_all_music(&mut cx.rules());
		let graphics = cx
			.es
			.window_graphics()
			.expect("the graphics object, which a game's screen has");
		let mut player = MoviePlayer::new();
		player.window = cx.es.jgl_state.graphsy_objects[graphics].window_handle();
		let movie = if space_race != 0 {
			source_literals::STR_RACE_MOVIE
		} else {
			source_literals::STR_VICTORY_MOVIE_FILE
		};
		let file = Scenario::resolve(&mut cx.rules(), movie, false).to_vec();
		let path = FixedString::<0x104>::from_text(&file);
		let fade = |cx: &mut UiCx<'_>, from: u32, to: u32| {
			if let Some(music) = cx.gs.build_music {
				Sound::fade(cx.es, music, from, to, 0x7d0);
			}
		};
		do_all_tasks(cx);
		GraphicWindow::fill(cx, id, 0x8000_0000);
		dispatch::update(cx, id);
		fade(cx, 0, 0xffff_ffff);
		do_all_tasks(cx);
		let mut play = |cx: &mut UiCx<'_>, x: i32, y: i32| {
			let _sound = 0;
			player.play(cx, path.view(), x, y);
		};
		if cx.es.jgl_state.graphsy_objects[graphics].set_temporary_resolution(0x280, 0x1e0) == 0 {
			play(cx, 0, 0x3c);
			cx.es.jgl_state.graphsy_objects[graphics].reset_temporary_resolution();
		} else {
			let height = cx.gs.scenario.screen_height;
			let width = cx.gs.scenario.screen_width;
			play(cx, (width - 0x280) / 2, (height - 0x168) / 2);
		}
		fade(cx, 0xffff_ffff, 0);
		GraphicWindow::fill(cx, id, 0x8000_0000);
		if is_multiplayer(cx.gs) {
			let turn_window = cx.ui.windows.part::<Console>(id).turn_window.id;
			GraphicWindow::fill(cx, turn_window, 0x8000_0000);
		}
		do_all_tasks(cx);
		player.destruct();
	}
}
