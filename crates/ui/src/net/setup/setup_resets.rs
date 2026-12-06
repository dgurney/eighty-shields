//! The network game's resets as a new game's setup begins
//! (`net::setup_resets`).

use civ3_base::literals::source::{
	str_conquests_biq, version_letter, version_major, version_minor,
};
use civ3_engine::regions::WindowId;
use civ3_game::net::mp_player;

use crate::mp_setup_screen::MpSession;
use crate::net::poll::MpPlayers;
use crate::state::UiCx;

impl MpPlayers {
	/// (0x00467d20, mp_reset_players) The players' side of the steps as a new
	/// game begins: no gos, no turn's player, no turn begun and no turn's end.
	pub fn reset(&mut self) {
		self.gos = 0;
		self.unknown_04 = -1;
		self.unknown_08 = -1;
		self.unknown_0c = 0;
		self.started_at = 0;
		self.turn_player = -1;
		self.turn_begun = -2;
		// The flags' first eight as two dwords and the ninth as a byte
		// (0x00467d20).
		self.turn_ended = [0; 9];
	}
}

impl MpSession {
	/// (0x00485870, mp_player_records_clear) Every one of the 32 players'
	/// records as its constructor leaves it. A method of the staging screen
	/// that reads nothing of it.
	pub fn clear_player_records(cx: &mut UiCx<'_>, id: WindowId) {
		for k in 0..mp_player::all {
			cx.ui.net.record_mut(k).reset();
		}
	}
}

/// (0x004848a0, mp_game_type_reset) The setup's choices as a new setup
/// begins: no type nor kind, the rules' flags 0x481df, the Normal speed, no
/// saved game, the version's and the standard rules' file, and the victory
/// conditions and limits at the game's own. A `fresh` one (the main menu's
/// passes 1; 0x00484dc0's three pass 0 or 1) also takes the map's world
/// choices as the map holds them (Map::world, the final ones), a new seed,
/// difficulty 2 and no machines nor address.
pub fn game_type_reset(cx: &mut UiCx<'_>, fresh: bool) {
	let world = cx.gs.scenario.map.world.clone();
	let s = &mut cx.ui.net.mp_setup;
	s.game_type = 0;
	s.game_kind = 0;
	if fresh {
		s.barbarians = world.barbarian_activity;
		s.landmass = world.final_landmass;
		s.ocean_coverage = world.final_ocean_coverage;
		s.temperature = world.final_temperature;
		s.age = world.final_age;
		s.world_size = world.world_size;
		s.seed = civ3_core::timer::milliseconds();
		s.difficulty = 2;
	}
	s.version_major = *version_major.get();
	s.version_minor = *version_minor.get();
	s.version_letter = *version_letter.get();
	s.time_limit = 0;
	s.victory_points = 50000;
	s.turn_limit = 0;
	// Its low byte alone, as the original writes it (0x0048495d).
	s.ai_patrol = (s.ai_patrol & !0xff) | 1;
	s.victory = [1, 20000, 100000, 0x42, 0x42, 10, 10, 5, 100, 0x19, 1000];
	s.gold_for_capture = 0;
	s.aggression = 2;
	s.rules_file.assign(str_conquests_biq.get());
	if fresh {
		s.machine_count = 0;
		s.session_address.chars[0] = 0;
	}
	s.load_path.chars[0] = 0;
	s.turn_timer = 1;
	s.rules = 0x481df;
}
