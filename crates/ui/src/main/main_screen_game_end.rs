//! The main screen's end of a game, the Retire command's question and the
//! victory movies.

use civ3_base::FixedString;
use civ3_engine::audio::{Sound, SoundWaveManager};
use civ3_engine::regions::WindowId;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::scenario::Scenario;

use crate::dispatch;
use crate::engine::form::Form;
use crate::engine::graphics::movies::MoviePlayer;
use crate::engine::window::message_pump::pump_messages_idle;
use crate::main::main_screen::frame_popup;
use crate::main_screen::MainScreen;
use crate::popup::GamePopup;
use crate::state::UiCx;

mod source_literals {
	civ3_base::string!(pub str_race_movie = b"Art\\Movies\\race.bik");
	civ3_base::string!(pub str_really_retire = b"REALLYRETIRE");
	civ3_base::string!(pub str_victory_movie_file = b"Art\\Movies\\victory_movie.bik");
}

impl MainScreen {
	/// The Retire command: REALLYRETIRE asked on a popup on the stack, and
	/// where the player agrees the game ended in a retirement
	/// (civ3::victory::retire). The screen is the main screen, which the
	/// retirement reaches through the rules' interface.
	pub fn retire(cx: &mut UiCx<'_>, id: WindowId) {
		// The retirement runs while the popup, a local of the frame, is
		// still there: its destructor comes at the frame's end.
		frame_popup(cx, |cx, popup| {
			let script = cx.ui.script_path.view().to_vec();
			// The game popup's own slot, called explicitly.
			GamePopup::set_script_text(
				cx,
				popup,
				&script,
				source_literals::str_really_retire.get(),
				-1,
				None,
				0,
				None,
			);
			if crate::popup::Popup::show(cx, popup, 0, None) != 0 {
				civ3_game::victory_end::retire(&mut cx.rules());
			}
		});
	}

	/// The victory movie, or with `race` the space race's, played over the
	/// cleared screen with the map's music faded out and in again: at 640
	/// by 480 where the display takes the mode, else in the middle of the
	/// screen; the turn window cleared too in a network game.
	pub fn victory_movie(cx: &mut UiCx<'_>, id: WindowId, race: u8) {
		let mut path = FixedString::<0x104>::new();
		civ3_game::audio_policy::game_cleanup(&mut cx.rules());
		let graphics = cx
			.es
			.window_graphics()
			.expect("the graphics object, which a game's screen has");
		let mut player = MoviePlayer::new();
		player.window = cx.es.jgl_state.graphsy_objects[graphics].window_handle();
		civ3_game::install::min_install();
		let movie = if race != 0 {
			source_literals::str_race_movie.get()
		} else {
			source_literals::str_victory_movie_file.get()
		};
		let file = Scenario::resolve(&mut cx.rules(), movie, false).to_vec();
		path.assign(&file);
		let fade = |cx: &mut UiCx<'_>, from: u32, to: u32| {
			if let Some(music) = cx.gs.map_music {
				Sound::fade(cx.es, music, from, to, 0x7d0);
			}
		};
		pump_messages_idle(cx);
		Form::clear(cx, id, 0x8000_0000);
		dispatch::present(cx, id);
		fade(cx, 0, 0xffff_ffff);
		pump_messages_idle(cx);
		let mut play = |cx: &mut UiCx<'_>, x: i32, y: i32| {
			let sound = SoundWaveManager::direct_sound(cx.es);
			player.play(cx, path.view(), x, y, sound);
		};
		if cx.es.jgl_state.graphsy_objects[graphics].switch_mode(0x280, 0x1e0) == 0 {
			play(cx, 0, 0x3c);
			cx.es.jgl_state.graphsy_objects[graphics].restore_mode();
		} else {
			let height = cx.gs.scenario.screen_height;
			let width = cx.gs.scenario.screen_width;
			play(cx, (width - 0x280) / 2, (height - 0x168) / 2);
		}
		fade(cx, 0xffff_ffff, 0);
		Form::clear(cx, id, 0x8000_0000);
		if is_multiplayer(cx.gs) {
			let turn_window = cx.ui.windows.part::<MainScreen>(id).turn_window.id;
			Form::clear(cx, turn_window, 0x8000_0000);
		}
		pump_messages_idle(cx);
		player.destruct();
	}
}
