//! A committed save loaded headlessly as the rules harness loads it: the
//! game's and the engine's static objects made in the start-up's
//! order (`civ3_app::game_start`'s initialize_game_objects), the game's part
//! of the start-up (WinMain's flavours' preferences, the units' art's step,
//! the save's version, the scenario's start-up, a game's start made ready),
//! then `load_game` and `save_game`, with `Headless` in the interface's
//! place. Headless load and save tests start from here.
//!
//! The game's start-up also starts the engine (jgl, the window, the palettes,
//! the fonts, the timers) and makes the interface's static objects and its
//! screens; none of that is state that the save or the value hash reads, and
//! the interface is not this crate's, so the start-up here leaves it out but
//! for the game's part of one of the interface's static objects, the tutorial's
//! TUTR record.

use std::path::{Path, PathBuf};

use civ3_engine::game::win_main::unit_art;
use civ3_engine::regions::UiRect;
use civ3_engine::state::EngineState;

use crate::game_statics as statics;
use crate::save::save::{load_game, save_game};
use crate::scenario::Scenario;
use crate::state::{Cx, GameState};
use crate::testing::Headless;
use crate::win_main::flavors;

/// The game's three states as the start-up leaves them.
pub struct Session {
	pub es: Box<EngineState>,
	pub gs: Box<GameState>,
	pub ui: Headless,
}

impl Session {
	pub fn cx(&mut self) -> Cx<'_> {
		Cx {
			gs: &mut self.gs,
			es: &mut self.es,
			ui: &mut self.ui,
		}
	}

	/// The static objects and the start-up, as the game runs them
	/// (initialize_game_objects, then init_engine_and_scenario) but for the
	/// engine's start and the interface's screens.
	pub fn start() -> Self {
		let mut es = Box::new(EngineState::new());
		let gs = GameState::new(&mut es);
		let mut s = Session {
			es,
			gs,
			ui: Headless::default(),
		};
		s.construct_statics();
		s.start_up();
		s
	}

	/// initialize_game_objects' constructors of the game's and the engine's
	/// static objects, in its order.
	fn construct_statics(&mut self) {
		let mut cx = self.cx();
		statics::unit_art_initialize(&mut cx);
		statics::trivial_static_initialize(cx.gs);
		crate::net::mp_object::init(cx.gs);
		statics::campaign_record_initialize(&mut cx);
		crate::save::scenario_life::static_init(&mut cx);
		statics::input_timer_initialize(cx.gs);
		statics::lava_initialize(cx.gs);
		statics::save_guid_initialize(cx.gs);
		statics::path_finder_initialize(cx.gs);
		{
			use crate::audio_policy::*;
			unused_playlist_initialize(cx.gs, cx.es);
			menu_sound_initialize(cx.gs, cx.es);
			credits_sound_initialize(cx.gs, cx.es);
			unit_sounds_initialize(cx.gs, cx.es);
			interface_sounds_initialize(cx.gs, cx.es);
			diplomacy_sounds_initialize(cx.gs, cx.es);
			button_hover_sound_initialize(cx.gs, cx.es);
			ok_click_sound_initialize(cx.gs, cx.es);
			diplomacy_sound_initialize(cx.gs, cx.es);
		}
		statics::city_list_initialize(cx.gs);
		statics::colony_list_initialize(cx.gs);
		statics::airbase_list_initialize(cx.gs);
		statics::radar_tower_list_initialize(cx.gs);
		statics::outpost_list_initialize(cx.gs);
		statics::victory_location_list_initialize(cx.gs);
		statics::unit_list_initialize(cx.gs);
		statics::tile_units_initialize(cx.gs);
		statics::players_initialize(cx.gs);
		statics::game_initialize(cx.gs);
		statics::opengl_renderer_initialize(&mut cx);
		statics::history_initialize(cx.gs);
		crate::audio_policy::title_sound_initialize(cx.gs, cx.es);
		statics::static_palette_initialize(&mut cx);
		statics::palaces_initialize(cx.gs);
		statics::trade_net_initialize(cx.gs);
		statics::remark_groups_initialize(cx.gs);
		statics::replay_city_tiles_initialize(cx.gs);
		statics::replay_initialize(cx.gs);
		statics::deferred_deletions_initialize(cx.gs);
		// The interface's tutorial_initialize: Tutorial::Tutorial's part of
		// the game's TUTR record (the lessons' popup and the screen's state
		// are the interface's).
		crate::tutorial::Tutorial::construct(cx.gs);
		statics::flak_units_initialize(cx.gs);
		statics::stealth_target_candidates_initialize(cx.gs);
		statics::dummy_tile_initialize(cx.gs);
		let es = &mut *cx.es;
		use civ3_engine::graphics::palette_list as palettes;
		use civ3_engine::text::text_fields as text;
		civ3_engine::engine_statics::sprite_temporary_initialize(es);
		civ3_engine::audio_boot::sound_wave_static_initialize(es);
		civ3_engine::audio_boot::sound_midi_static_initialize(es);
		civ3_engine::audio_boot::sound_input_static_initialize(es);
		palettes::palette_primary_initialize(es);
		palettes::palette_secondary_initialize(es);
		palettes::palette_list_global_initialize(es);
		palettes::sprite_global_initialize(es);
		text::text_reader_global_init(es);
		text::prefs_value_init(es);
		text::prefs_value2_init(es);
		text::text_indexes_init(es);
		text::text_buffer_init(es);
		use civ3_engine::graphics::{
			engine_check_box_sprites as boxes, snippet_sprites as sprites,
		};
		sprites::text_sprite_first_initialize(es);
		sprites::text_sprite_third_initialize(es);
		sprites::text_sprite_second_initialize(es);
		boxes::engine_check_box_sprite_first_initialize(es);
		boxes::engine_check_box_sprite_second_initialize(es);
		boxes::engine_check_box_sprite_third_initialize(es);
		civ3_engine::text::fonts::font_global_initialize(es);
		civ3_engine::engine_statics::unread_dword_initialize(es);
	}

	/// The rules harness's start-up (init_engine_and_scenario): the game's
	/// random state and the C runtime's seeded with 1, WinMain's flavours'
	/// preferences, the units' art set up for the harness's screen of 1024
	/// by 768, the save's version, the scenario's screen and start-up, and a
	/// game's start made ready.
	fn start_up(&mut self) {
		let mut cx = self.cx();
		cx.gs.game.random.state = 1;
		cx.es.rand.srand(1);
		flavors::read_prefs(&mut cx);
		civ3_engine::audio_helpers::debug_trace();
		let screen = UiRect {
			left: 0,
			top: 0,
			right: 1024,
			bottom: 768,
		};
		unit_art::set_up(cx.es, &screen);
		crate::game_start::save_version_reset(cx.gs);
		cx.gs.scenario.screen_width = 1024;
		cx.gs.scenario.screen_height = 768;
		assert!(
			!Scenario::start_up(&mut cx),
			"the scenario's start-up failed"
		);
		crate::turn_loop::game_prepare_start(&mut cx);
	}

	/// load_game of the game's path `path`: a `save::load` result.
	pub fn load(&mut self, path: &[u8]) -> i32 {
		load_game(&mut self.cx(), path)
	}

	/// save_game to the game's path `path`, uncompressed, with a new GUID:
	/// the bytes written.
	pub fn save(&mut self, path: &[u8]) -> u32 {
		save_game(&mut self.cx(), path, false, None)
	}
}

/// A scratch folder that goes with its value.
pub struct Scratch(pub PathBuf);

impl Scratch {
	pub fn new(what: &str) -> Self {
		let dir = std::env::temp_dir().join(format!("civ3-{what}-{}", std::process::id()));
		let _ = std::fs::remove_dir_all(&dir);
		std::fs::create_dir_all(&dir).unwrap();
		Scratch(dir)
	}

	pub fn path(&self) -> &Path {
		&self.0
	}
}

impl Drop for Scratch {
	fn drop(&mut self) {
		let _ = std::fs::remove_dir_all(&self.0);
	}
}
