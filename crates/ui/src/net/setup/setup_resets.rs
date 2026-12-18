//! The network game's resets as a new game's setup begins
//! (`net::setup_resets`).

use civ3_base::literals::source::{
	STR_CONQUESTS_BIQ, VERSION_LETTER, VERSION_MAJOR, VERSION_MINOR,
};
use civ3_game::biq::world_size::WorldSize;
use civ3_game::net::mp_player;

use crate::mp_setup_screen::NetSetupWindow;
use crate::net::mp_setup;
use crate::net::poll::Civ3Host;
use crate::state::UiCx;

impl Civ3Host {
	/// (0x00467d20, Civ3Host::Initialize) The players' side of the steps as a new
	/// game begins: no GO messages, no turn's player, no turn begun and no turn's end.
	pub fn initialize(&mut self) {
		self.go_count = 0;
		self.reserved = [-1, -1, 0];
		self.started_at = 0;
		self.turn_player = -1;
		self.turn_begun = -2;
		// The flags' first eight as two dwords and the ninth as a byte
		// (0x00467d20).
		self.turn_ended = [0; 9];
	}
}

impl NetSetupWindow {
	/// (0x00485870, mp_player_records_clear) Every one of the 32 players'
	/// records as its constructor leaves it. A method of the staging screen
	/// that reads nothing of it.
	pub fn initialize_players(cx: &mut UiCx<'_>) {
		for k in 0..mp_player::ALL {
			cx.ui.net.record_mut(k).reset();
		}
	}
}

/// (0x004848a0, mp_game_type_reset) The setup's choices as a new setup
/// begins: no type nor kind, the rules' flags 0x481df, the Normal speed, no
/// saved game, the version's and the standard rules' file, and the victory
/// conditions and limits at the game's own. A `fresh` one (the main menu's
/// passes 1; 0x00484dc0's three pass 0 or 1) also takes the map's world
/// choices as the map holds them (Civ3World::world, the final ones), a new seed,
/// difficulty 2 and no machines nor address.
pub fn game_type_reset(cx: &mut UiCx<'_>, fresh: bool) {
	let world = cx.gs.scenario.map.world;
	let setup = &mut cx.ui.net.mp_setup;
	setup.game_type = mp_setup::SIMULTANEOUS_MOVES;
	setup.game_kind = 0;
	if fresh {
		setup.barbarians = world.barbarian_activity;
		setup.landmass = world.final_landmass;
		setup.ocean_coverage = world.final_ocean_coverage;
		setup.temperature = world.final_temperature;
		setup.age = world.final_age;
		setup.world_size = WorldSize::choice(world.world_size);
		setup.seed = civ3_core::timer::milliseconds();
		setup.difficulty = 2;
	}
	setup.version_major = *VERSION_MAJOR.get();
	setup.version_minor = VERSION_MINOR;
	setup.version_letter = *VERSION_LETTER.get();
	setup.time_limit = 0;
	setup.victory_points = 50000;
	setup.turn_limit = 0;
	// Its low byte alone, as the original writes it (0x0048495d).
	setup.ai_patrol = (setup.ai_patrol & !0xff) | 1;
	setup.victory = [1, 20000, 100000, 0x42, 0x42, 10, 10, 5, 100, 0x19, 1000];
	setup.gold_for_capture = 0;
	setup.aggression = 2;
	setup.rules_file.assign(STR_CONQUESTS_BIQ);
	if fresh {
		setup.machine_count = 0;
		setup.session_address.chars[0] = 0;
	}
	setup.load_path.chars[0] = 0;
	setup.turn_timer = 1;
	setup.rules = 0x481df;
}
