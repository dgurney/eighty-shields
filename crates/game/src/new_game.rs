//! A new game's setup, which gives each player a civilization and makes the
//! map, generated or the scenario's; the start, which resets the game and
//! puts each player at a start location; a player's start; and the game's
//! reset of its lists.
//!
//! The setup draws the random civilizations on the C runtime's rand, whose
//! state is the engine's, in the original's order.

use civ3_base::literals::source::str_grid_on;
use civ3_base::x86::divide_error;
use civ3_base::{Fields, FixedString};
use civ3_core::timer::milliseconds;

use crate::audio_policy::initialize_map_music;
use crate::biq::civilization::Civilization;
use crate::game::{Game, NewGame, clamp_int};
use crate::game_start::start_players;
use crate::id_list::{IdList, ListItem, deferred_delete};
use crate::map::Map;
use crate::net::multiplayer::is_multiplayer;
use crate::palace::Palace;
use crate::player::Player;
use crate::prefs;
use crate::save::scenario_load::read_calendar;
use crate::scenario::Scenario;
use crate::state::{Cx, GameState, scenario};

/// The custom leader that the setup's screens give the screen player:
/// NewGame's 0xe4 to 0x19b, the conquests.ini keys from CustomLeaderName
/// on, and a player's 0x10fc to 0x11b3, where the start copies it. The
/// setup passes it to the start by value.
#[derive(Clone, Debug, Default, Fields)]
pub struct CustomLeader {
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
	/// 0xb4, NewGame's unknown_198
	pub unknown_b4: i32,
}

// The last byte of Game::barbarian_tribes_in_use is outside the original
// clear.
const cleared_game_bytes: usize = 0x4b;

/// A list of objects emptied as the reset inlines it: its free list and last
/// cleared, then where it has slots each one freed and its object, if any,
/// handed to the deferred deletion.
fn empty<H: ListItem>(gs: &mut GameState, list: fn(&mut GameState) -> &mut IdList<H>) {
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
const mode_new: i32 = 0;
const mode_automatic: i32 = 2;
const mode_scenario: i32 = 3;
// What the screen gives where the players' choices were made (else -1,
// cancelled).
const screen_done: i32 = 1;
// A world size's limits: the map's width and height, even, from 16 to 362,
// its distance between civilizations from 1, and its civilizations from 1
// to 31.
const size_min: i32 = 0x10;
const size_max: i32 = 0x16a;
const players_max: i32 = 0x1f;
// Game::flags: the AI's random civilizations are left to the start, which
// gives them by the culture groups of their neighbours [likely: the
// "culturally linked start locations" rule].
const culturally_linked: u32 = 1 << 6;
// A player's civilization that the start locations give: any.
const any_civilization: i32 = -2;
// The progress dialog's steps of a new game: the start's and the map's.
const steps_generated: i32 = 5;
const steps_scenario: i32 = 0xe;

fn rand_(cx: &mut Cx<'_>) -> i32 {
	cx.es.rand.rand() as i32
}

/// Whether a civilization is seafaring. The screen player's civilization is
/// -1 where no free one was drawn, whose record the original reads before
/// the civilizations; none outside the records is seafaring.
fn seafaring_civ(gs: &GameState, civ: i32) -> bool {
	if civ < 0 || civ >= gs.scenario.civilization_count {
		return false;
	}
	scenario::civilization(gs, civ).has_trait(Civilization::seafaring as i32) as u8 != 0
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
fn saved_leader(ng: &NewGame) -> CustomLeader {
	CustomLeader {
		leader_name: ng.leader_name,
		leader_title: ng.leader_title,
		formal_name: ng.formal_name,
		noun: ng.noun,
		adjective: ng.adjective,
		gender: ng.gender,
		unknown_b4: ng.unknown_198,
	}
}

fn save_leader(ng: &mut NewGame, leader: &CustomLeader) {
	ng.leader_name = leader.leader_name;
	ng.leader_title = leader.leader_title;
	ng.formal_name = leader.formal_name;
	ng.noun = leader.noun;
	ng.adjective = leader.adjective;
	ng.gender = leader.gender;
	ng.unknown_198 = leader.unknown_b4;
}

/// The screen player's civilization drawn where it is the random one (the
/// count of civilizations): one playable that no player has, from a place
/// drawn on rand; -1 where none is.
fn draw_screen_civ(cx: &mut Cx<'_>, civs: &[i32; Player::count as usize]) -> i32 {
	let civilization_count = cx.gs.scenario.civilization_count;
	let start = draw_start(cx, civilization_count);
	let mut free = false;
	let mut civ = 0;
	for j in 1..civilization_count {
		civ = civ_after(start, j, civilization_count);
		if playable(cx.gs, civ) {
			free = true;
			for k in 0..cx.gs.scenario.map.civ_count {
				free = civs[k as usize] != civ;
				if !free {
					break;
				}
			}
		}
		if free {
			break;
		}
	}
	if free { civ } else { -1 }
}

/// The new game's setup (0x0054e140): `mode` 2 takes each
/// player's civilization from the setup's factions, drawing the random ones
/// on the C runtime's rand; the others ask the screen of the players' choices
/// first (0 for a new game, 3 for a scenario's, which keeps the scenario's
/// world size), which can cancel it. Then the map, generated or the
/// scenario's, the start, and the setup's preferences saved. 1 where it was
/// cancelled, else 0.
pub fn set_up(cx: &mut Cx<'_>, mode: i32) -> i32 {
	// The players' civilizations by player (from player 1).
	let mut civs = [-1i32; Player::count as usize];
	let mut leader = saved_leader(&cx.gs.new_game);
	let generated = !(mode == mode_scenario && cx.gs.scenario.sections_loaded[1] != 0);
	read_calendar(cx);
	if !is_multiplayer(cx.gs) && cx.gs.tutorial.on != 0 {
		cx.gs.new_game.difficulty = 0;
	}
	if generated {
		let gs = &mut *cx.gs;
		let world_size =
			scenario::record(&gs.scenario.world_sizes, gs.scenario.map.world.world_size);
		let (width, height, civ_distance, size_civs) = (
			world_size.width,
			world_size.height,
			world_size.civ_distance,
			world_size.civ_count,
		);
		let s = &mut *gs.scenario;
		s.map.width = (clamp_int(width, size_min, size_max) as u32 & !1) as i32;
		s.map.height = (clamp_int(height, size_min, size_max) as u32 & !1) as i32;
		s.map.civ_distance = clamp_int(civ_distance, 1, size_max);
		let players = if s.leader_count > 0 && s.first_human_player > -1 {
			s.leader_count
		} else {
			size_civs
		};
		s.map.civ_count = clamp_int(players, 1, players_max);
	}
	Scenario::set_up_leaders(cx);
	let mut screen_civ;
	let mut count = 1;
	if mode == mode_automatic {
		let gs = &mut *cx.gs;
		let ng = &gs.new_game;
		let g = &mut gs.game;
		g.flags = ng.rules;
		g.difficulty = ng.difficulty;
		let limit = ng.turn_limit;
		g.turn_limit = if limit < 1 {
			1
		} else if limit > 1000 {
			1000
		} else {
			limit
		};
		g.victory_point_limit = ng.victory_point_limit;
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
		g.unknown_340 = conditions;
		g.gold_for_capture = ng.gold_for_capture;
		g.aggression = ng.aggression;
		let civilization_count = gs.scenario.civilization_count;
		screen_civ = gs.new_game.factions[0];
		if screen_civ <= 0 || screen_civ > civilization_count {
			screen_civ = 1;
		}
		// Each other player's faction, or where it is none of the
		// civilizations the random one (the count), but none past the
		// seventh player where the game is not of the setup's kind 2.
		for i in 1..gs.scenario.map.civ_count {
			let mut f = gs.new_game.factions[i as usize];
			if f < 0 || f > civilization_count {
				let kind = Game::has_setup_kind(gs, 2);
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
		if count >= gs.scenario.map.civ_count {
			count = gs.scenario.map.civ_count;
		}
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
	} else {
		let mut chosen_civilization = 0;
		cx.ui.player_setup_open(cx.gs, cx.es);
		let cancelled = cx.ui.player_setup_run(
			cx.gs,
			cx.es,
			&mut chosen_civilization,
			&mut civs,
			&mut leader,
			mode == mode_new,
		) != screen_done;
		screen_civ = chosen_civilization;
		for k in 0..cx.gs.scenario.map.civ_count {
			let v = civs[k as usize];
			if v != 0 && v != -1 {
				count += 1;
			}
		}
		if screen_civ == cx.gs.scenario.civilization_count {
			screen_civ = draw_screen_civ(cx, &civs);
		}
		cx.ui.player_setup_close(cx.gs, cx.es);
		if cancelled {
			return 1;
		}
	}
	cx.gs.scenario.map.civ_count = count.clamp(1, 31);
	cx.gs.scenario.game_setup.unknown_1a72 = u8::from(mode == mode_scenario);
	save_leader(&mut cx.gs.new_game, &leader);
	// The seafaring civilizations, whose players start by the sea; the AI's
	// random ones drawn on rand, but where the start draws them: one not
	// playable, or one no player has.
	let mut seafaring = i32::from(seafaring_civ(cx.gs, screen_civ));
	let civilization_count = cx.gs.scenario.civilization_count;
	for k in 0..count {
		if cx.gs.game.flags & culturally_linked == 0 && civs[k as usize] == civilization_count {
			let start = draw_start(cx, civilization_count);
			for j in 0..civilization_count {
				let civ = civ_after(start, j, civilization_count);
				let mut take = !playable(cx.gs, civ);
				if !take {
					take = true;
					let mut q = 0;
					while q < count && take {
						if civs[q as usize] == civ || screen_civ == civ {
							take = false;
						}
						q += 1;
					}
				}
				if take {
					civs[k as usize] = civ;
					break;
				}
			}
		}
		let v = civs[k as usize];
		if v != 0 && v >= 0 && v < civilization_count && seafaring_civ(cx.gs, v) {
			seafaring += 1;
		}
	}
	// The same civilizations as the last game's keep its count.
	if mode == mode_new {
		let ng = &cx.gs.new_game;
		let mut same = screen_civ == ng.final_civs[0];
		let mut k = 0;
		while same && k < count {
			// The original indexes this array through the adjacent words.
			same = Some(civs[k as usize]) == final_civ(ng, k as usize + 1);
			k += 1;
		}
		if same {
			seafaring = ng.seafaring;
		}
	}
	cx.gs.new_game.seafaring = seafaring;
	if generated {
		Map::prepare_generation(cx);
		let seed = cx.gs.new_game.seed;
		Map::generate_world(cx, seed, seafaring);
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
		ng.final_world_size = w.world_size;
	} else {
		// The scenario's start locations, of player 0 on, any for the
		// random civilization.
		let mut scenario_civs = [-1i32; Player::count as usize];
		scenario_civs[0] = screen_civ;
		for k in 1..count {
			let v = civs[(k - 1) as usize];
			scenario_civs[k as usize] = if v == civilization_count {
				any_civilization
			} else {
				v
			};
		}
		Map::set_up_scenario(cx, count, &mut scenario_civs);
		screen_civ = scenario_civs[0];
		for k in 1..count {
			let v = scenario_civs[k as usize];
			civs[(k - 1) as usize] = if v == any_civilization {
				civilization_count
			} else {
				v
			};
		}
		cx.gs.new_game.seed = 0;
	}
	if prefs::read_int(cx, str_grid_on.get(), 0, 0) != 0 {
		cx.ui.show_grid(cx.gs, cx.es);
	}
	let steps = (count
		+ if cx.gs.scenario.sections_loaded[1] != 0 {
			steps_scenario
		} else {
			steps_generated
		}) as u32;
	cx.ui.progress_begin(cx.gs, cx.es, steps);
	start_players(cx, count, &mut civs, screen_civ, leader, false);
	let screen_player = cx.ui.screen_player();
	let era = cx.gs.players[screen_player as usize].era;
	initialize_map_music(cx, screen_player as u32, era as u32, 1);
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
pub fn reset(cx: &mut Cx<'_>) {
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
	for p in 0..Palace::count {
		cx.gs.palaces[p as usize].reset();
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
	let g = &mut cx.gs.game;
	g.play_time = 0;
	g.ticks_at_save = milliseconds();
	g.debug_bits = 0;
	g.human_players = 0;
	g.player_bits = 0;
	g.races = 0;
	g.end_kind = -1;
	g.winner = -1;
	g.un_countdown = 0;
	g.turn = 0;
	g.unit_count = 0;
	g.city_count = 0;
	g.colony_count = 0;
	g.airbase_count = 0;
	g.radar_tower_count = 0;
	g.outpost_count = 0;
	g.victory_location_count = 0;
	g.nuclear_events = 0;
	g.warming_level = 0;
	Game::reset_wonder_arrays(cx.gs);
	Game::reset_tech_array(cx.gs);
	let g = &mut cx.gs.game;
	for k in 0..cleared_game_bytes {
		g.barbarian_tribes_in_use.0[k] = 0;
	}
	g.unknown_13c = [0; 4];
	Game::reset_building_arrays(cx.gs);
}
