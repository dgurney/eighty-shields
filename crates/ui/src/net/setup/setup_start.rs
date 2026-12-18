//! The game's start from the network game's setup (`net::session`): the
//! setup's limits and rules into the game, then a saved game's players or a
//! new game's civilizations, map and players.

use civ3_base::x86::bit;
use civ3_engine::regions::WindowId;
use civ3_game::biq::civilization::GameRace;
use civ3_game::game::clamp_int;
use civ3_game::map::Civ3World;
use civ3_game::net::mp_player;
use civ3_game::new_game::CustomLeaderInfo;
use civ3_game::player::{CustomText, Leader};
use civ3_game::state::scenario;

use crate::main_screen::{Console, GameInterface};
use crate::mp_setup_screen::NetSetupWindow;
use crate::net::mp_setup;
use crate::state::UiCx;

/// The setup's limits, rules and victory conditions into the game, the
/// game's own where the setup's are 0.
fn take_limits(cx: &mut UiCx<'_>) {
	let setup = &cx.ui.net.mp_setup;
	let game = &mut cx.gs.game;
	game.difficulty = setup.difficulty;
	game.flags = setup.rules;
	let turns = if setup.turn_limit != 0 {
		setup.turn_limit
	} else {
		540
	};
	game.turn_limit = clamp_int(turns, 1, 1000);
	game.victory_point_limit = if setup.victory_points != 0 {
		setup.victory_points
	} else {
		50000
	};
	game.time_limit = if setup.time_limit != 0 {
		(setup.time_limit as u32).wrapping_mul(60000)
	} else {
		0
	};
	// The first five conditions' defaults; the others are taken as they are.
	const DEFAULTS: [i32; 5] = [1, 20000, 100000, 0x42, 0x42];
	for k in 0..11 {
		let v = setup.victory[k];
		game.victory_conditions[k] = if k < 5 && v == 0 { DEFAULTS[k] } else { v };
	}
	game.gold_for_capture = setup.gold_for_capture;
	game.aggression = setup.aggression;
}

/// A saved game's start: the people's players marked, and the players of
/// the slots nobody plays out of the game, the others' too past the eight.
fn start_saved(cx: &mut UiCx<'_>) {
	cx.gs.game.human_players = 0;
	for k in 1..=mp_player::MACHINES {
		let kind = cx.ui.net.record(k).kind;
		if kind == mp_player::PERSON || kind == mp_player::REMOTE {
			cx.gs.game.human_players |= 1 << k;
		}
		if (kind == mp_player::OPEN || kind == mp_player::CLOSED)
			&& cx.gs.game.active_players & bit(cx.gs.players[k as usize].id) != 0
		{
			Leader::check_elimination(&mut cx.rules(), k as i32, -1, 0, false);
		}
	}
	for p in mp_player::RECORDS..Leader::COUNT {
		if cx.gs.game.active_players & bit(cx.gs.players[p as usize].id) != 0 {
			Leader::check_elimination(&mut cx.rules(), p as i32, -1, 0, true);
		}
	}
}

/// A random civilization (the RACE count) drawn for a slot: on from a draw
/// of rand modulo the civilizations less the barbarians, the first that the
/// scenario lets play and no slot has. Where none is, the slot keeps the
/// random one.
fn draw_civ(cx: &mut UiCx<'_>, record: u32) {
	let count = cx.gs.scenario.civilization_count;
	let others = ((count - 1) as u32) & 0xffff;
	let start = if others != 0 {
		((cx.es.rand.rand() as i32 % others as i32) as u32) & 0xffff
	} else {
		0
	};
	for k in 1..count {
		let civ = (k + start as i32) % (count - 1) + 1;
		if !cx.gs.scenario.game_setup.is_playable(civ) {
			continue;
		}
		let taken = (1..=mp_player::MACHINES).any(|s| cx.ui.net.record(s).civ == civ);
		if taken {
			continue;
		}
		cx.ui.net.record_mut(record).civ = civ;
		return;
	}
}

/// A new map's choices clamped into the map, and the map generated with the
/// count of the players' civilizations that are seafaring. A record's
/// civilization below none (another machine's record) counts as none.
fn generate_map(cx: &mut UiCx<'_>) {
	let mut seafaring = 0;
	for k in 1..=mp_player::MACHINES {
		let record = cx.ui.net.record(k);
		let civ = record.civ;
		if record.kind == mp_player::OPEN
			|| record.kind == mp_player::CLOSED
			|| civ <= 0
			|| civ >= cx.gs.scenario.civilization_count
		{
			continue;
		}
		if scenario::civilization(cx.gs, civ).has_civ_bonus(GameRace::SEAFARING) {
			seafaring += 1;
		}
	}
	let setup = &cx.ui.net.mp_setup;
	let world_size = setup.size_index(cx.gs.scenario.size_choices());
	cx.gs.scenario.map.world.world_size = world_size;
	let (width, height, distance) = {
		let size = scenario::record(cx.gs.scenario.world_sizes.as_deref(), world_size);
		(size.width, size.height, size.civ_distance)
	};
	let map = &mut cx.gs.scenario.map;
	// Even, as the new game's setup makes them.
	map.width = clamp_int(width, 0x10, 0x16a) & !1;
	map.height = clamp_int(height, 0x10, 0x16a) & !1;
	map.civ_distance = clamp_int(distance, 1, 0x16a);
	let world = &mut map.world;
	world.aridity = clamp_int(setup.aridity, 0, 3);
	world.chosen_barbarian_activity = clamp_int(setup.barbarians, -1, 4);
	world.ocean_coverage = clamp_int(setup.ocean_coverage, 0, 4);
	world.age = clamp_int(setup.age, 0, 3);
	world.landmass = clamp_int(setup.landmass, 0, 3);
	world.temperature = clamp_int(setup.temperature, 0, 3);
	let seed = setup.seed as i32;
	Civ3World::init_world(&mut cx.rules());
	Civ3World::build_world(&mut cx.rules(), seed, seafaring);
}

/// A scenario's map set up for the players, each of whose civilization the
/// scenario's set-up can change: none (-1) taken as a random one, and a
/// random one passed as -2.
fn set_up_scenario_map(cx: &mut UiCx<'_>, players: i32) {
	let mut civs = [-1i32; 32];
	let count = cx.gs.scenario.civilization_count;
	for k in 1..=mp_player::MACHINES {
		let record = cx.ui.net.record_mut(k);
		if record.kind == mp_player::OPEN || record.kind == mp_player::CLOSED {
			continue;
		}
		if record.civ < 0 {
			record.civ = count;
		}
		let civ = record.civ;
		civs[(k - 1) as usize] = if civ >= count { -2 } else { civ };
	}
	let seed = cx.ui.net.mp_setup.seed;
	Civ3World::config_loaded_world(&mut cx.rules(), players, &mut civs, Some(seed));
	let random = cx.gs.scenario.civilization_count;
	for k in 0..players {
		let civ = civs[k as usize];
		cx.ui.net.record_mut(k as u32 + 1).civ = if civ == -2 { random } else { civ };
	}
}

impl NetSetupWindow {
	/// (0x0048dde0, mp_setup_start_game) The game started from the setup: its
	/// limits and rules, a saved game's players out of the game where their
	/// slots are, or a new game's civilizations drawn for the random slots,
	/// the map generated or the scenario's set up, and the players started.
	pub fn setup_hotseat_game(cx: &mut UiCx<'_>, id: WindowId) {
		cx.gs.game.is_offline_mp = 1;
		if cx.ui.net.mp_setup.game_type == mp_setup::EMAIL {
			cx.gs.game.is_pbem = 1;
		}
		let from_save = cx.ui.windows.part::<NetSetupWindow>(id).from_save != 0;
		if !from_save {
			take_limits(cx);
		}
		crate::mp::mp_setup_session::fix_player_numbers(cx);
		if from_save {
			start_saved(cx);
			return;
		}
		// The players: the slots somebody plays, each of whom takes its name,
		// and a civilization drawn for those of a random one.
		let players = (1..=mp_player::MACHINES)
			.filter(|&k| {
				let kind = cx.ui.net.record(k).kind;
				kind != mp_player::OPEN && kind != mp_player::CLOSED
			})
			.count() as i32;
		for k in 1..=mp_player::MACHINES {
			let record = cx.ui.net.record(k);
			if record.kind != mp_player::REMOTE
				&& record.kind != mp_player::AI
				&& record.kind != mp_player::PERSON
			{
				continue;
			}
			// strcpy into a field of 0x20 bytes, which a record's name of up
			// to 0x103 characters runs past into the player's fields after it.
			let name = record.name.view().to_vec();
			cx.gs.players[k as usize].copy_custom_text(CustomText::LeaderName, &name);
			if cx.ui.net.record(k).civ >= cx.gs.scenario.civilization_count {
				draw_civ(cx, k);
			}
		}
		cx.gs.scenario.map.civ_count = players.clamp(1, 0x1f);
		let scenario_map = cx.gs.scenario.sections_loaded[1] != 0;
		if !scenario_map {
			generate_map(cx);
		} else {
			set_up_scenario_map(cx, players);
		}
		// The progress's steps: a scenario's map of a new setup takes nine
		// more.
		let steps = players as u32 + if scenario_map && !from_save { 0xe } else { 5 };
		let gui = cx.ui.game_interface();
		GameInterface::begin_progress(cx, gui, steps, 1, None);
		// The custom leader passed is the frame's, which a hotseat game's start
		// never reads (`civ3_game::game_start`): a frame of zeros, but the
		// adjective's first byte, which the original clears (0x0048e010).
		let leader = CustomLeaderInfo::default();
		civ3_game::game_start::setup_game(&mut cx.rules(), players, &mut [], -1, leader, true);
		let main = cx.ui.console.id;
		let sp = cx.ui.windows.part::<Console>(main).screen_player as u32;
		let era = cx.gs.players[sp as usize].era as u32;
		civ3_game::audio_policy::load_music(&mut cx.rules(), sp, era, 1);
	}
}
