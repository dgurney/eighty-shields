//! A new game's setup, which gives each player a civilization and makes the
//! map, generated or the scenario's; the start, which resets the game and
//! puts each player at a start location; a player's start; and the game's
//! reset of its lists.
//!
//! The setup draws the random civilizations on the C runtime's rand, whose
//! state is the engine's, in the original's order.

use civ3_base::literals::source::STR_GRID_ON;
use civ3_base::x86::divide_error;
use civ3_base::{Fields, FixedString};
use civ3_core::timer::milliseconds;

use crate::audio_policy::load_music;
use crate::biq::civilization::GameRace;
use crate::biq::world_size::WorldSize;
use crate::game::{Game, NewGame};
use crate::game_start::setup_game;
use crate::map::Civ3World;
use crate::net::multiplayer::is_multiplayer;
use crate::player::Leader;
use crate::prefs;
use crate::save::scenario_load::init_calendar_preference;
use crate::scenario::Scenario;
use crate::state::{Cx, GameState, scenario};
use crate::trash_array::{ListItem, TrashArray, deferred_delete};

/// The custom leader that the setup's screens give the screen player:
/// NewGame's 0xe4 to 0x19b, the conquests.ini keys from CustomLeaderName
/// on, and a player's 0x10fc to 0x11b3, where the start copies it. The
/// setup passes it to the start by value.
#[derive(Clone, Debug, Default, Fields)]
pub struct CustomLeaderInfo {
	/// 0x00
	pub leader_name: FixedString<0x20>,
	/// 0x20
	pub leader_title: FixedString<0x18>,
	/// 0x38
	pub formal_name: FixedString<0x28>,
	/// 0x60
	pub noun: FixedString<0x28>,
	/// 0x88
	pub adjective: FixedString<0x28>,
	/// 0xb0
	pub gender: i32,
	/// 0xb4, NewGame's custom_leader_marker
	pub custom_leader_marker: i32,
}

// The last byte of Game::barbarian_tribes_in_use is outside the original
// clear.
const CLEARED_GAME_BYTES: usize = 0x4b;

/// A list of objects emptied as the reset inlines it: its free list and last
/// cleared, then where it has slots each one freed and its object, if any,
/// handed to the deferred deletion.
fn empty<H: ListItem>(gs: &mut GameState, list: fn(&mut GameState) -> &mut TrashArray<H>) {
	let l = list(gs);
	l.free_head = -1;
	l.free_count = 0;
	l.last = -1;
	let Some(mut slots) = l.slots.take() else {
		return;
	};
	let capacity = l.capacity.max(0) as usize;
	for slot in slots.iter_mut().take(capacity) {
		slot.next_free = -1;
		if let Some(item) = slot.item.take() {
			deferred_delete(&mut gs.deferred_deletions, Some(item.deferred()));
		}
	}
	list(gs).slots = Some(slots);
}

// The setup's modes: the players' choices taken as they are (a quick
// start), and a scenario's (whose map, where it has one, is the
// scenario's); the others ask them on the screen.
const MODE_NEW: i32 = 0;
const MODE_AUTOMATIC: i32 = 2;
const MODE_SCENARIO: i32 = 3;
// A world size's limits: the map's width and height, even, from 16 to 362,
// its distance between civilizations from 1, and its civilizations from 1
// to 31.
const SIZE_MIN: i32 = 0x10;
const SIZE_MAX: i32 = 0x16a;
const PLAYERS_MAX: i32 = 0x1f;
// Game::flags: the AI's random civilizations are left to the start, which
// gives them by the culture groups of their neighbours [likely: the
// "culturally linked start locations" rule].
const CULTURALLY_LINKED: u32 = 1 << 6;
// A player's civilization that the start locations give: any.
const ANY_CIVILIZATION: i32 = -2;
// The progress dialog's steps of a new game: the start's and the map's.
const STEPS_GENERATED: i32 = 5;
const STEPS_SCENARIO: i32 = 0xe;

fn rand_(cx: &mut Cx<'_>) -> i32 {
	cx.es.rand.rand() as i32
}

/// Whether a civilization is seafaring. The screen player's civilization is
/// -1 where no free one was drawn, whose record the original reads before
/// the civilizations; none outside the records is seafaring.
fn seafaring_civ(gs: &GameState, civ: i32) -> bool {
	(0..gs.scenario.civilization_count).contains(&civ)
		&& scenario::civilization(gs, civ).has_civ_bonus(GameRace::SEAFARING)
}

fn playable(gs: &GameState, civ: i32) -> bool {
	gs.scenario.game_setup.is_playable(civ)
}

/// A draw where the civilizations start: rand() of the count but the
/// barbarians' (its low word), 0 for a word of 0; its low word.
fn draw_start(cx: &mut Cx<'_>, civ_count: i32) -> i32 {
	let of = (civ_count - 1) as u32 & 0xffff;
	if of == 0 {
		0
	} else {
		(rand_(cx) % of as i32) & 0xffff
	}
}

/// The civilization `at` places after `start`, of all but the barbarians
/// (RACE 0); the original's idiv.
fn civ_after(start: i32, at: i32, civ_count: i32) -> i32 {
	let of = civ_count - 1;
	if of == 0 || (of == -1 && start + at == i32::MIN) {
		divide_error("game_set_up");
	}
	(start + at) % of + 1
}

/// The setup's ActualCiv `i`: the 31 of final_civs, then the word after
/// them, seafaring, which the original reads through the array. Past that
/// is the campaign record's start, never a civilization's: none.
fn final_civ(ng: &NewGame, i: usize) -> Option<i32> {
	match i {
		0..=30 => Some(ng.final_civs[i]),
		31 => Some(ng.seafaring),
		_ => None,
	}
}

/// The same written: past seafaring the original writes into the campaign
/// record's start, which is ignored here to avoid an out-of-bounds write.
fn set_final_civ(ng: &mut NewGame, i: usize, civ: i32) {
	match i {
		0..=30 => ng.final_civs[i] = civ,
		31 => ng.seafaring = civ,
		_ => {}
	}
}

/// The setup's custom leader, NewGame's 0xe4 to 0x19b.
fn saved_leader(ng: &NewGame) -> CustomLeaderInfo {
	CustomLeaderInfo {
		leader_name: ng.leader_name,
		leader_title: ng.leader_title,
		formal_name: ng.formal_name,
		noun: ng.noun,
		adjective: ng.adjective,
		gender: ng.gender,
		custom_leader_marker: ng.custom_leader_marker,
	}
}

fn save_leader(ng: &mut NewGame, leader: &CustomLeaderInfo) {
	ng.leader_name = leader.leader_name;
	ng.leader_title = leader.leader_title;
	ng.formal_name = leader.formal_name;
	ng.noun = leader.noun;
	ng.adjective = leader.adjective;
	ng.gender = leader.gender;
	ng.custom_leader_marker = leader.custom_leader_marker;
}

/// The screen player's civilization drawn where it is the random one (the
/// count of civilizations): one playable that no player has, from a place
/// drawn on rand; -1 where none is.
fn draw_screen_civ(cx: &mut Cx<'_>, civs: &[i32; Leader::COUNT as usize]) -> i32 {
	let civilization_count = cx.gs.scenario.civilization_count;
	let start = draw_start(cx, civilization_count);
	let gs = &*cx.gs;
	(1..civilization_count)
		.map(|j| civ_after(start, j, civilization_count))
		.find(|&civ| {
			playable(gs, civ) && (0..gs.scenario.map.civ_count).all(|k| civs[k as usize] != civ)
		})
		.unwrap_or(-1)
}

/// The new game's setup (0x0054e140): `mode` 2 takes each
/// player's civilization from the setup's factions, drawing the random ones
/// on the C runtime's rand; the others ask the screen of the players' choices
/// first (0 for a new game, 3 for a scenario's, which keeps the scenario's
/// world size), which can cancel it. Then the map, generated or the
/// scenario's, the start, and the setup's preferences saved. 1 where it was
/// cancelled, else 0.
pub fn config_game(cx: &mut Cx<'_>, mode: i32) -> i32 {
	// The players' civilizations by player (from player 1).
	let mut civs = [-1i32; Leader::COUNT as usize];
	let mut leader = saved_leader(&cx.gs.new_game);
	let generated = !(mode == MODE_SCENARIO && cx.gs.scenario.sections_loaded[1] != 0);
	init_calendar_preference(cx);
	if !is_multiplayer(cx.gs) && cx.gs.tutorial.active != 0 {
		cx.gs.new_game.difficulty = 0;
	}
	if generated {
		let gs = &mut *cx.gs;
		let world_size = scenario::record(
			gs.scenario.world_sizes.as_deref(),
			gs.scenario.map.world.world_size,
		);
		let (width, height, civ_distance, size_civs) = (
			world_size.width,
			world_size.height,
			world_size.civ_distance,
			world_size.civ_count,
		);
		let scenario = &mut *gs.scenario;
		scenario.map.width = width.clamp(SIZE_MIN, SIZE_MAX) & !1;
		scenario.map.height = height.clamp(SIZE_MIN, SIZE_MAX) & !1;
		scenario.map.civ_distance = civ_distance.clamp(1, SIZE_MAX);
		let players = if scenario.leader_count > 0 && scenario.first_human_player > -1 {
			scenario.leader_count
		} else {
			size_civs
		};
		scenario.map.civ_count = players.clamp(1, PLAYERS_MAX);
	}
	Scenario::validate_players(cx);
	let mut count = 1;
	let mut screen_civ = if mode == MODE_AUTOMATIC {
		let gs = &mut *cx.gs;
		let ng = &gs.new_game;
		let game = &mut gs.game;
		game.flags = ng.rules;
		game.difficulty = ng.difficulty;
		game.turn_limit = ng.turn_limit.clamp(1, 1000);
		game.victory_point_limit = ng.victory_point_limit;
		let conditions = [
			ng.cities_to_eliminate,
			ng.one_city_culture,
			ng.all_cities_culture,
			ng.domination_terrain,
			ng.domination_population,
			ng.points_wonders,
			ng.points_kills,
			ng.points_advances,
			ng.points_cities,
			ng.points_locations,
			ng.points_princess,
		];
		game.victory_conditions = conditions;
		game.gold_for_capture = ng.gold_for_capture;
		game.aggression = ng.aggression;
		let civilization_count = gs.scenario.civilization_count;
		let mut screen_civ = gs.new_game.factions[0];
		if screen_civ <= 0 || screen_civ > civilization_count {
			screen_civ = 1;
		}
		// Each other player's faction, or where it is none of the
		// civilizations the random one (the count), but none past the
		// seventh player where the game is not of the setup's kind 2.
		for i in 1..gs.scenario.map.civ_count {
			let mut f = gs.new_game.factions[i as usize];
			if f < 0 || f > civilization_count {
				let kind = Game::is_mod(gs, 2);
				f = if !kind && i >= 7 {
					0
				} else {
					civilization_count
				};
			}
			civs[(i - 1) as usize] = f;
			if f != 0 && f != -1 {
				count += 1;
			}
		}
		count = count.min(gs.scenario.map.civ_count);
		// A civilization that two players have, or one the screen player
		// has, becomes the random one for the others.
		for i in 1..count {
			let v = civs[(i - 1) as usize];
			if v <= 0 || v >= civilization_count {
				continue;
			}
			if screen_civ == v {
				civs[(i - 1) as usize] = civilization_count;
				continue;
			}
			for k in 1..count {
				if k != i && civs[(k - 1) as usize] == civs[(i - 1) as usize] {
					civs[(k - 1) as usize] = civilization_count;
				}
			}
		}
		if screen_civ == civilization_count {
			screen_civ = draw_screen_civ(cx, &civs);
		}
		screen_civ
	} else {
		cx.ui.player_setup_open(cx.gs, cx.es);
		let (chosen_civilization, done) =
			cx.ui
				.player_setup_run(cx.gs, cx.es, &mut civs, &mut leader, mode == MODE_NEW);
		for k in 0..cx.gs.scenario.map.civ_count {
			let v = civs[k as usize];
			if v != 0 && v != -1 {
				count += 1;
			}
		}
		let screen_civ = if chosen_civilization == cx.gs.scenario.civilization_count {
			draw_screen_civ(cx, &civs)
		} else {
			chosen_civilization
		};
		cx.ui.player_setup_close(cx.gs, cx.es);
		// Back keeps the chosen civilization. Keep its edited or cleared
		// names with it instead of restoring the previous game's leader.
		if done || cx.gs.expanded_civs.is_some() {
			save_leader(&mut cx.gs.new_game, &leader);
		}
		if !done {
			return 1;
		}
		screen_civ
	};
	cx.gs.scenario.map.civ_count = count.clamp(1, 31);
	cx.gs.scenario.game_setup.is_scenario = u8::from(mode == MODE_SCENARIO);
	// The seafaring civilizations, whose players start by the sea; the AI's
	// random ones drawn on rand, but where the start draws them: one not
	// playable, or one no player has.
	let mut seafaring = i32::from(seafaring_civ(cx.gs, screen_civ));
	let civilization_count = cx.gs.scenario.civilization_count;
	for k in 0..count {
		if cx.gs.game.flags & CULTURALLY_LINKED == 0 && civs[k as usize] == civilization_count {
			let start = draw_start(cx, civilization_count);
			for j in 0..civilization_count {
				let civ = civ_after(start, j, civilization_count);
				// The loop runs only with a count of at least one, so the
				// screen player's civilization is always compared.
				let take = !playable(cx.gs, civ)
					|| (screen_civ != civ && (0..count).all(|q| civs[q as usize] != civ));
				if take {
					civs[k as usize] = civ;
					break;
				}
			}
		}
		let v = civs[k as usize];
		if (1..civilization_count).contains(&v) && seafaring_civ(cx.gs, v) {
			seafaring += 1;
		}
	}
	// The same civilizations as the last game's keep its count.
	if mode == MODE_NEW {
		let ng = &cx.gs.new_game;
		// The original indexes this array through the adjacent words.
		let same = screen_civ == ng.final_civs[0]
			&& (0..count).all(|k| Some(civs[k as usize]) == final_civ(ng, k as usize + 1));
		if same {
			seafaring = ng.seafaring;
		}
	}
	cx.gs.new_game.seafaring = seafaring;
	if generated {
		Civ3World::init_world(cx);
		let seed = cx.gs.new_game.seed;
		Civ3World::build_world(cx, seed, seafaring);
		let gs = &mut *cx.gs;
		let w = &gs.scenario.map.world;
		let ng = &mut gs.new_game;
		ng.seed = gs.scenario.map.seed;
		ng.final_aridity = w.final_aridity;
		ng.final_barbarian_activity = w.barbarian_activity;
		ng.final_landmass = w.final_landmass;
		ng.final_ocean_coverage = w.final_ocean_coverage;
		ng.final_temperature = w.final_temperature;
		ng.final_age = w.final_age;
		// The ordinary game reuses both preferences. An extra
		// scenario choice occupies Huge's slot once play starts.
		let last = WorldSize::LEGACY_COUNT - 1;
		ng.final_world_size = w.world_size.min(last);
		if ng.world_size > WorldSize::RANDOM {
			ng.world_size = last;
		}
	} else {
		// The scenario's start locations, of player 0 on, any for the
		// random civilization.
		let mut scenario_civs = [-1i32; Leader::COUNT as usize];
		scenario_civs[0] = screen_civ;
		for k in 1..count {
			let v = civs[(k - 1) as usize];
			scenario_civs[k as usize] = if v == civilization_count {
				ANY_CIVILIZATION
			} else {
				v
			};
		}
		Civ3World::config_loaded_world(cx, count, &mut scenario_civs, None);
		screen_civ = scenario_civs[0];
		for k in 1..count {
			let v = scenario_civs[k as usize];
			civs[(k - 1) as usize] = if v == ANY_CIVILIZATION {
				civilization_count
			} else {
				v
			};
		}
		cx.gs.new_game.seed = 0;
	}
	if prefs::read_int(cx, STR_GRID_ON, 0, 0) != 0 {
		cx.ui.show_grid(cx.gs, cx.es);
	}
	let steps = (count
		+ if cx.gs.scenario.sections_loaded[1] != 0 {
			STEPS_SCENARIO
		} else {
			STEPS_GENERATED
		}) as u32;
	cx.ui.progress_begin(cx.gs, cx.es, steps);
	setup_game(cx, count, &mut civs, screen_civ, leader, false);
	let screen_player = cx.ui.screen_player();
	let era = cx.gs.players[screen_player as usize].era;
	load_music(cx, screen_player as u32, era as u32, 1);
	cx.gs.new_game.final_civs[0] = screen_civ;
	// The original uses the unclamped count. A full scenario's list can
	// extend the copy through seafaring and into the adjoining list's vptr.
	for k in 0..count {
		set_final_civ(&mut cx.gs.new_game, k as usize + 1, civs[k as usize]);
	}
	prefs::write_setup(cx);
	0
}

/// The game's lists of units, cities, colonies, airbases, victory locations,
/// radar towers and outposts emptied, the palaces and the history reset, and
/// the game's counts and turn cleared (0x0059fd80): at a game's
/// end and a new one's start.
///
/// The units' list, then the units on each tile's (which holds no objects,
/// and whose slots it frees whether it has them or not), the palaces, the
/// palace's view and the history, then the cities', colonies' and airbases'
/// lists, the victory locations', radar towers' and outposts' cleared by
/// their own method, the main screen's selected unit and its units, and the
/// game's counts and arrays.
pub fn reset_game(cx: &mut Cx<'_>) {
	empty(cx.gs, |gs| &mut gs.unit_list.0);
	let tile_units = &mut cx.gs.tile_units;
	tile_units.free_head = -1;
	tile_units.free_count = 0;
	tile_units.last = -1;
	let capacity = tile_units.capacity.max(0) as usize;
	if let Some(slots) = tile_units.slots.as_mut() {
		for slot in slots.iter_mut().take(capacity) {
			slot.next = -1;
			slot.unit = 0;
		}
	}
	for palace in &mut cx.gs.palaces {
		palace.reset();
	}
	cx.ui.reset_palace_view();
	cx.gs.history.clear();
	empty(cx.gs, |gs| &mut gs.city_list.0);
	empty(cx.gs, |gs| &mut gs.colony_list.0);
	empty(cx.gs, |gs| &mut gs.airbase_list.0);
	let GameState {
		victory_location_list,
		radar_tower_list,
		outpost_list,
		deferred_deletions,
		..
	} = &mut *cx.gs;
	victory_location_list.clear(deferred_deletions, true);
	radar_tower_list.clear(deferred_deletions, true);
	outpost_list.clear(deferred_deletions, true);
	cx.ui.select_unit(cx.gs, cx.es, None, 0);
	cx.ui.reset_main_screen(cx.gs, cx.es);
	let game = &mut cx.gs.game;
	game.elapsed_time_ms = 0;
	game.elapsed_time_start_ms = milliseconds();
	game.debug_bits = 0;
	game.human_players = 0;
	game.active_players = 0;
	game.active_races = 0;
	if let Some(extra) = &mut cx.gs.expanded_civs {
		extra.in_play = 0;
	}
	game.end_kind = -1;
	game.winner = -1;
	game.un_countdown = 0;
	game.turn = 0;
	game.unit_count = 0;
	game.city_count = 0;
	game.colony_count = 0;
	game.airbase_count = 0;
	game.radar_tower_count = 0;
	game.outpost_count = 0;
	game.victory_location_count = 0;
	game.nuclear_events = 0;
	game.warming_level = 0;
	Game::init_wonders(cx.gs);
	Game::reset_techs(cx.gs);
	let game = &mut cx.gs.game;
	game.barbarian_tribes_in_use.0[..CLEARED_GAME_BYTES].fill(0);
	game.reserved_after_rankings = [0; 4];
	Game::init_governor_flags(cx.gs);
}
