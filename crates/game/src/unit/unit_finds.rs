//! What a unit finds on a tile it enters and what it takes off one: a
//! goody hut and its outcome, a barbarian camp, a flag's unit back at its
//! capital, the units a battle's winner captures or destroys, and a
//! pillage or bombard.
//!
//! neighbor_offset's offsets and the hut's flag of its outcome are locals.

use crate::biq::civilization::GameRace;
use civ3_base::x86::bit;
use civ3_engine::graphics::snippets::text_param_string;

use crate::audio_policy::{play_civ_sound, update_build_music};
use crate::battle_manager::BattleManager;
use crate::biq::unit_type::UnitPrototype;
use crate::city::City;
use crate::game::Game;
use crate::interface::HutValue;
use crate::map::Civ3World;
use crate::map::map::{city_at, neighbor_offset};
use crate::map::map_queries::{direction, nearest_city};
use crate::map::occupancy::holder_at;
use crate::map::{Tile, TileRef};
use crate::net::multiplayer::{is_multiplayer, is_multiplayer_host};
use crate::player::Leader;
use crate::replay::ReplaySystem;
use crate::source_literals::{
	STR_BOMB_FAILED, STR_BOMBARD_FAILED, STR_THEIR_BOMB_FAILED, STR_THEIR_BOMBARD_FAILED,
};
use crate::state::map::tile_at;
use crate::state::units::Stack;
use crate::state::{Cx, GameState, find_city, find_unit, player, scenario};
use crate::unit::animation_queue as mp;
use crate::unit::{Unit, UnitRef};

const HUT_ODDS: [i32; 63] = [
	2, 2, 2, 1, 1, 1, 0, 0, 0, //
	9, 8, 7, 5, 4, 3, 1, 0, 0, //
	12, 11, 9, 7, 6, 4, 2, 1, 0, //
	15, 14, 11, 9, 8, 5, 3, 1, 0, //
	17, 16, 13, 11, 10, 6, 4, 2, 1, //
	19, 18, 15, 13, 12, 7, 5, 3, 2, //
	3, 7, 7, 7, 7, 7, 7, 7, 7,
];

const STR_BOMB_SUCCEEDED: &[u8] = b"BOMBSUCCEEDED";
const STR_BOMBARD_SUCCEEDED: &[u8] = b"BOMBARDSUCCEEDED";
const STR_CAPTURE_BARBARIAN: &[u8] = b"CAPTURE_BARBARIAN";
const STR_HAVE_ARTY_DESTROYED: &[u8] = b"HAVEARTYDESTROYED";
const STR_HAVE_DESTROYED: &[u8] = b"HAVEDESTROYED";
const STR_THEIR_BOMB_SUCCEEDED: &[u8] = b"THEIRBOMBSUCCEEDED";
const STR_THEIR_BOMBARD_SUCCEEDED: &[u8] = b"THEIRBOMBARDSUCCEEDED";
const STR_THEIR_UNIT_CAPTURED: &[u8] = b"THEIRUNITCAPTURED";
const STR_THEIR_UNITS_CAPTURED: &[u8] = b"THEIRUNITSCAPTURED";
const STR_UNIT_CAPTURED: &[u8] = b"UNITCAPTURED";
const STR_UNIT_DESTROYED: &[u8] = b"UNITDESTROYED";
const STR_UNITS_CAPTURED: &[u8] = b"UNITSCAPTURED";
const STR_UNITS_DESTROYED: &[u8] = b"UNITSDESTROYED";

const NONE: u32 = 0xFFFF_FFFF;
/// The hut's outcomes (player_hut_kind's kinds): gold, a map of the land
/// around, a city, nothing, the settler of start_unit_1, a unit, a tech,
/// barbarians.
mod outcome {
	pub const GOLD: i32 = 0;
	pub const MAP_AROUND: i32 = 1;
	pub const CITY: i32 = 2;
	pub const NOTHING: i32 = 3;
	pub const SETTLER: i32 = 4;
	pub const UNIT: i32 = 5;
	pub const TECH: i32 = 6;
	pub const BARBARIANS: i32 = 7;
}
/// The game's flag that keeps huts from giving cities [guess: its name].
const NO_HUT_CITIES: u32 = 0x400;
/// The flags of the scenario's flag games (capture the flag, return it).
const FLAG_GAMES: u32 = 0x24000;
/// The hut's draws: of the kind, by 20, the tribe, by 15 of a culture
/// group, a tech's chance, by 100, the land's tiles revealed and a city's
/// people added, by 4.
const KIND_DRAW: u32 = 20;
const TRIBES_PER_GROUP: u32 = 15;
const TECH_DRAW: u32 = 100;
const MAP_DRAW: u32 = 4;
const PEOPLE_DRAW: u32 = 4;
/// The tribe of none.
const NO_TRIBE: i32 = 0x4b;
/// The gold of a hut before and from the 50th turn, and a camp's.
const EARLY_GOLD: i32 = 25;
const LATE_GOLD: i32 = 50;
const LATE_TURN: i32 = 50;
const CAMP_GOLD: i32 = 25;
/// The sounds of a hut's gold and of the rest (play_civ_sound).
const SOUND_GOLD: u32 = 6;
const SOUND_HUT: u32 = 3;
/// The tiles a map reveals: neighbor_offset's 1 to 0x4c; the terrain of the
/// coast it reveals off the landmass too.
const MAP_TILES: i32 = 0x4d;
const COAST: i32 = 0xb;
/// Minimum distances to the nearest city for the two hut outcomes.
const HUT_CITY_MIN_DISTANCE: i32 = 4;
const BARBARIAN_CITY_DISTANCE: i32 = 2;
/// The barbarians' units a hut may spawn.
const BARBARIAN_UNITS: i32 = 4;
/// The hut's techs: the eras it gives, the depth of their prerequisites.
const MOST_TECH_ERA: i32 = 1;
const MOST_DEPTH: i32 = 4;
const LEAST_DEPTH: i32 = -9999;
/// The tile's overlays (Tile::overlays): a goody hut, a camp, what a
/// pillage takes and what it takes of the rest, a barricade, a fortress,
/// craters; the river's bits (land improvements).
const HUT_BIT: u32 = 0x20;
const CAMP_BIT: u32 = 0x80;
const PILLAGED: u32 = 0xf000_001f;
const PILLAGEABLE: u32 = 0x1000_001f;
const LAND_IMPROVEMENTS: u32 = 0xf;
const BARRICADE_BIT: u32 = 0x1000_0000;
const FORTRESS_BIT: u32 = 0x10;
const RAILROAD_BIT: u32 = 2;
const CRATERS_BIT: u32 = 0x100;
/// The game's flags of the flag games (Game::flags): capture the flag,
/// return it.
const CAPTURE_THE_FLAG: u32 = 0x4000;
const RETURN_THE_FLAG: u32 = 0x20000;
/// The capture and death animations both follow the battle animation setting.
const KIND_CAPTURED: u32 = 10;
const KIND_DEATH: u32 = 6;
/// The replay's kind of a flag's return.
const REPLAY_FLAG: u8 = 10;
const HAS_ATTACKED: u32 = 4;
/// The air class, whose bombards are bombings.
const AIR: i32 = 2;
/// The kinds of aggression a pillage counts against a tile's owner.
const AGGRESSION_PILLAGE: i32 = 1;

fn type_has(gs: &GameState, r#type: i32, ability: u32) -> bool {
	scenario::unit_type(gs, r#type).has_ability(ability as i32)
}
/// What the original inlines of has_ability: the unit's type's ability, or
/// that of its army's units.
fn type_or_army_has(gs: &GameState, unit: UnitRef, ability: u32) -> bool {
	let of_army = Unit::army_type(gs, unit);
	if type_has(gs, gs.units[unit].r#type, ability) {
		return true;
	}
	of_army != -1 && type_has(gs, of_army, ability)
}

fn text_param(cx: &mut Cx<'_>, index: u32, text: &[u8]) {
	text_param_string(cx.es, index, text, NONE as i32, NONE as i32);
}
fn sound(cx: &mut Cx<'_>, player_slot: i32, effect: u32) {
	if cx.ui.screen_player() == player(cx.gs, player_slot as u32).id {
		play_civ_sound(cx, effect);
	}
}
fn on_screen(cx: &Cx<'_>, x: i32, y: i32) -> bool {
	cx.ui.tile_on_screen(cx.gs, x, y, 0, 0)
}
fn screen_id(cx: &Cx<'_>) -> i32 {
	player(cx.gs, cx.ui.screen_player() as u32).id
}
/// Whether the screen player has explored the tile at (x, y).
fn screen_explored(cx: &Cx<'_>, x: i32, y: i32) -> bool {
	cx.gs.tiles[tile_at(cx.gs, x, y)].explored & bit(screen_id(cx)) != 0
}
/// Whether the screen player sees (x, y): the first of the tile's bits by
/// its index, the others by tile_at.
fn screen_sees(cx: &Cx<'_>, x: i32, y: i32) -> bool {
	let tile = &cx.gs.tiles[tile_at(cx.gs, x, y)];
	(tile.visible[0] | tile.visible[1] | tile.visible[2] | tile.visible_by_recon)
		& bit(screen_id(cx))
		!= 0
}

fn draw(gs: &mut GameState, limit: u32) -> i32 {
	gs.game.random.draw(limit) & 0xffff
}
fn has_civ_bonus(gs: &GameState, player_slot: i32, t: i32) -> bool {
	let race = player(gs, player_slot as u32).race;
	scenario::civilization(gs, race).has_civ_bonus(t)
}

/// The tribe a hut's message names: the first not in use of the 15 of the
/// player's civilization's culture group, from one drawn, or none. A tribe
/// past the game's bytes of the tribes in use, of an edited scenario's
/// culture group, is not one to name.
fn hut_tribe(gs: &mut GameState, player_slot: i32) -> i32 {
	let from = draw(gs, TRIBES_PER_GROUP);
	let race = player(gs, player_slot as u32).race;
	let base = scenario::civilization(gs, race)
		.culture_group
		.wrapping_mul(TRIBES_PER_GROUP as i32);
	for k in 0..TRIBES_PER_GROUP as i32 {
		let tribe = base + (k + from) % TRIBES_PER_GROUP as i32;
		let in_use = gs
			.game
			.barbarian_tribes_in_use
			.get(tribe as u32 as usize)
			.copied()
			.unwrap_or(1);
		if in_use == 0 {
			return if tribe == -1 { NO_TRIBE } else { tribe };
		}
	}
	NO_TRIBE
}

/// The quotient of the game's cities by the other players in it, which a
/// game of one player divides by none.
fn cities_each(gs: &GameState) -> i32 {
	let total = gs.game.city_count;
	let players = crate::city::city_queries::count_bits(gs.game.active_players) as i32;
	if players == 1 || (total == i32::MIN && players == 0) {
		civ3_base::x86::divide_error("Leader::apply_goody_hut_outcome");
	}
	total / (players - 1)
}

/// The longest of the prerequisites' chains (tech_chain_depth) from `depth`,
/// at least -9999.
fn chain_depth(gs: &GameState, prerequisites: [i32; 4], depth: i32) -> i32 {
	prerequisites
		.iter()
		.map(|&prerequisite| Leader::tech_chain_depth(gs, prerequisite, depth))
		.fold(LEAST_DEPTH, i32::max)
}

/// A unit type's name, which a message shows.
fn type_name(gs: &GameState, r#type: i32) -> Vec<u8> {
	scenario::unit_type(gs, r#type).name.view().to_vec()
}

impl Leader {
	/// A goody hut's kind of outcome, by a draw of 20 against the odds of its
	/// difficulty (one less for a civilization of trait 2); none for a level
	/// outside the table.
	/// Leader::new_goody draws the outcome before Leader::do_goody checks
	/// whether it can be applied to this unit and tile.
	pub fn roll_goody_hut_outcome(gs: &mut GameState, player_: i32) -> i32 {
		const LEVELS: u32 = 9;
		let r = draw(gs, KIND_DRAW);
		let level = player(gs, player_ as u32).difficulty
			+ i32::from(!has_civ_bonus(gs, player_, GameRace::EXPANSIONIST));
		if !(0..LEVELS as i32).contains(&level) {
			return outcome::NOTHING;
		}
		let odds = |table: u32| HUT_ODDS[(table * LEVELS + level as u32) as usize];
		if gs.game.flags & NO_HUT_CITIES == 0 && r < odds(0) {
			return outcome::CITY;
		}
		if r < odds(1) {
			return outcome::TECH;
		}
		if r < odds(2) {
			return outcome::GOLD;
		}
		if r < odds(3) {
			return outcome::SETTLER;
		}
		if r < odds(4) {
			return outcome::MAP_AROUND;
		}
		if r < odds(5) {
			return outcome::UNIT;
		}
		odds(6)
	}

	/// The outcome at (x, y), drawn again until one comes about and its
	/// message is told; `unit` the unit that takes the hut, none for a city's.
	pub fn apply_goody_hut_outcome(
		cx: &mut Cx<'_>,
		player_: i32,
		x: i32,
		y: i32,
		mut kind: i32,
		unit: Option<UnitRef>,
	) {
		let message = |cx: &mut Cx<'_>, id: i32, tribe: i32, outcome: i32, value: HutValue<'_>| {
			cx.ui
				.hut_message(cx.gs, cx.es, id, x, y, tribe, outcome, value, 0);
		};
		let id_of = |gs: &GameState| player(gs, player_ as u32).id;
		let landmass = i32::from(cx.gs.tiles[tile_at(cx.gs, x, y)].continent());
		// For its distances to the nearest city, which the city's outcome
		// reads.
		nearest_city(
			cx.gs,
			x,
			y,
			id_of(cx.gs),
			landmass,
			NONE as i32,
			NONE as i32,
			None,
		);
		if cx.gs.game.flags & NO_HUT_CITIES != 0 && kind == outcome::CITY {
			kind = Leader::roll_goody_hut_outcome(cx.gs, player_);
		}
		loop {
			match kind {
				outcome::GOLD => {
					if cx.gs.tiles[tile_at(cx.gs, x, y)].resource() != -1 {
						kind = Leader::roll_goody_hut_outcome(cx.gs, player_);
						continue;
					}
					let amount = if cx.gs.game.turn >= LATE_TURN {
						LATE_GOLD
					} else {
						EARLY_GOLD
					};
					let q = &mut cx.gs.players[player_ as u32 as usize];
					let gold = q.gold_rest + amount + q.gold_key;
					q.set_treasury(gold);
					let resource = cx.gs.scenario.rules.default_money_resource;
					if resource != -1 {
						let t = tile_at(cx.gs, x, y);
						Tile::set_resource(cx.gs, t, resource);
						let r = cx.gs.scenario.rules.default_money_resource;
						let count = cx.gs.scenario.map.resource_count(r) as u32;
						cx.gs.scenario.map.set_resource_count(r, (count + 1) as i32);
					}
					sound(cx, player_, SOUND_GOLD);
					let id = id_of(cx.gs);
					let tribe = hut_tribe(cx.gs, player_);
					message(cx, id, tribe, outcome::GOLD, HutValue::Count(amount as u32));
					break;
				}
				outcome::MAP_AROUND => {
					for k in 1..MAP_TILES {
						let (dx, dy) = neighbor_offset(k);
						let map = &cx.gs.scenario.map;
						let nx = map.wrap_x(dx + x);
						let ny = map.wrap_y(dy + y);
						if !map.in_bounds(nx, ny) {
							continue;
						}
						let tile = &cx.gs.tiles[tile_at(cx.gs, nx, ny)];
						if i32::from(tile.continent()) != landmass && tile.terrain_type() != COAST {
							continue;
						}
						if draw(cx.gs, MAP_DRAW) != 0 {
							Leader::reveal_tile(cx, player_, nx, ny);
						}
					}
					cx.ui.redraw_sight();
					sound(cx, player_, SOUND_HUT);
					let id = id_of(cx.gs);
					let tribe = hut_tribe(cx.gs, player_);
					message(cx, id, tribe, outcome::MAP_AROUND, HutValue::Count(0));
					break;
				}
				outcome::CITY => {
					let id = id_of(cx.gs);
					let refuse = !has_civ_bonus(cx.gs, player_, GameRace::EXPANSIONIST)
						|| player(cx.gs, player_ as u32).city_count > cities_each(cx.gs)
						|| cx.gs.nearest_city_distance < HUT_CITY_MIN_DISTANCE
						|| player(cx.gs, player_ as u32).city_count == 0
						|| Game::ai_site_value(cx.gs, x, y, id, false, None) as u32 == 0
						|| cx.gs.game.flags & NO_HUT_CITIES != 0;
					if refuse {
						kind = Leader::roll_goody_hut_outcome(cx.gs, player_);
						continue;
					}
					let made = Leader::create_city(cx, player_, x, y, -1, -1, b"", true);
					// The original reads the city's id for the network
					// game's messages before it asks whether there is one.
					if is_multiplayer(cx.gs)
						&& let Some(made) = made
					{
						let made_id = cx.gs.cities[made].id;
						cx.ui.send_city_upkeep(cx.gs, cx.es, made_id, 0);
						let screen = cx.ui.screen_player();
						if i32::from(cx.gs.cities[made].owner) == screen {
							cx.ui.send_governor_settings(cx.gs, cx.es, made_id, screen);
							let name = cx.gs.cities[made].name.view().to_vec();
							cx.ui.send_city_rename(cx.gs, cx.es, made, &name);
						}
					}
					let Some(made) = made else {
						kind = Leader::roll_goody_hut_outcome(cx.gs, player_);
						continue;
					};
					if cx.gs.game.turn > LATE_TURN {
						let people = draw(cx.gs, PEOPLE_DRAW);
						City::add_population(cx.gs, made, people, NONE as i32);
					}
					if on_screen(cx, x, y) && screen_explored(cx, x, y) {
						// The original's further two arguments, 3 and 0, are unread.
						cx.ui.draw_tile(cx.gs, cx.es, x, y);
					}
					sound(cx, player_, SOUND_HUT);
					let id = id_of(cx.gs);
					let tribe = hut_tribe(cx.gs, player_);
					message(cx, id, tribe, outcome::CITY, HutValue::Count(0));
					break;
				}
				outcome::NOTHING => {
					let id = id_of(cx.gs);
					let tribe = hut_tribe(cx.gs, player_);
					message(cx, id, tribe, outcome::NOTHING, HutValue::Count(0));
					break;
				}
				outcome::SETTLER => {
					let q = player(cx.gs, player_ as u32);
					if i32::from(q.units_in_production[13]) + i32::from(q.units_by_strategy[13]) > 0
						|| q.city_count > cities_each(cx.gs)
					{
						kind = Leader::roll_goody_hut_outcome(cx.gs, player_);
						continue;
					}
					let start = cx.gs.scenario.rules.start_unit_1;
					let made = Leader::spawn_unit(
						cx,
						player_,
						start,
						x,
						y,
						NONE as i32,
						NONE as i32,
						0,
						0,
						NONE as i32,
					);
					if made.is_none() {
						kind = Leader::roll_goody_hut_outcome(cx.gs, player_);
						continue;
					}
					sound(cx, player_, SOUND_HUT);
					let r#type = cx.gs.scenario.rules.start_unit_1;
					let tribe = hut_tribe(cx.gs, player_);
					let id = id_of(cx.gs);
					let name = type_name(cx.gs, r#type);
					message(cx, id, tribe, outcome::SETTLER, HutValue::Text(&name));
					break;
				}
				outcome::UNIT => {
					let r#type = Leader::determine_goody_unit(cx.gs, player_, x, y);
					if r#type == cx.gs.scenario.unit_type_count {
						kind = Leader::roll_goody_hut_outcome(cx.gs, player_);
						continue;
					}
					let made = Leader::spawn_unit(
						cx,
						player_,
						r#type,
						x,
						y,
						NONE as i32,
						NONE as i32,
						0,
						0,
						NONE as i32,
					);
					let Some(made) = made else {
						kind = Leader::roll_goody_hut_outcome(cx.gs, player_);
						continue;
					};
					cx.gs.units[made].experience = 0;
					sound(cx, player_, SOUND_HUT);
					let id = id_of(cx.gs);
					let tribe = hut_tribe(cx.gs, player_);
					let name = type_name(cx.gs, r#type);
					message(cx, id, tribe, outcome::UNIT, HutValue::Text(&name));
					break;
				}
				outcome::TECH => {
					let era_now = player(cx.gs, player_ as u32).era;
					if era_now > 0 {
						kind = Leader::roll_goody_hut_outcome(cx.gs, player_);
						continue;
					}
					let mut best = None;
					let mut researching = None;
					let mut best_score = i32::MAX;
					for tech in 0..cx.gs.scenario.tech_count {
						let known = cx
							.gs
							.game
							.players_with_tech
							.as_ref()
							.expect("the game's techs")[tech as usize]
							as u32;
						if known & bit(id_of(cx.gs)) != 0 {
							continue;
						}
						let record = scenario::tech(cx.gs, tech);
						let (era, prerequisites) = (record.era, record.prerequisites);
						if era > player(cx.gs, player_ as u32).era || era == -1 {
							continue;
						}
						let ready = prerequisites
							.iter()
							.all(|&prerequisite| Leader::has_tech(cx.gs, player_, prerequisite));
						if !ready || era > MOST_TECH_ERA {
							continue;
						}
						if player(cx.gs, player_ as u32).research == tech {
							researching = Some(tech);
							continue;
						}
						if chain_depth(cx.gs, prerequisites, 1) > MOST_DEPTH {
							continue;
						}
						let chance = draw(cx.gs, TECH_DRAW);
						let score =
							Leader::ai_tech_value(cx.gs, player_, tech, false, false) + chance;
						if score < best_score {
							best = Some(tech);
							best_score = score;
						}
					}
					let Some(best) = best.or(researching) else {
						kind = Leader::roll_goody_hut_outcome(cx.gs, player_);
						continue;
					};
					sound(cx, player_, SOUND_HUT);
					let tribe = hut_tribe(cx.gs, player_);
					let id = id_of(cx.gs);
					let name = scenario::tech(cx.gs, best).name.view().to_vec();
					cx.ui.hut_message(
						cx.gs,
						cx.es,
						id,
						x,
						y,
						tribe,
						outcome::TECH,
						HutValue::Text(&name),
						best,
					);
					if is_multiplayer(cx.gs) {
						cx.ui.send_tech_achieved(cx.gs, cx.es, id, best, 0, 1, 1);
					} else {
						Leader::tech_achieved(cx, player_, best, false, 1, true);
					}
					break;
				}
				outcome::BARBARIANS => {
					let q = player(cx.gs, player_ as u32);
					let (cities, military) = (q.city_count, q.military_unit_count);
					if has_civ_bonus(cx.gs, player_, GameRace::EXPANSIONIST)
						|| cx.gs.nearest_city_steps < BARBARIAN_CITY_DISTANCE
						|| cities == 0
						|| military == 0
						|| unit.is_some_and(|u| {
							Unit::has_ability(cx.gs, u, UnitPrototype::ALL_TERRAIN_AS_ROADS as i32)
						}) {
						kind = Leader::roll_goody_hut_outcome(cx.gs, player_);
						continue;
					}
					let tribe = hut_tribe(cx.gs, player_);
					let (mut spawned, mut left, mut r#type) = (0, BARBARIAN_UNITS, 0);
					for k in 1..9 {
						let direction = (cx.gs.game.turn + k) % 8 + 1;
						let (dx, dy) = neighbor_offset(direction);
						let map = &cx.gs.scenario.map;
						let nx = map.wrap_x(x + dx);
						let ny = map.wrap_y(y + dy);
						if !map.in_bounds(nx, ny) {
							continue;
						}
						if cx.gs.tiles[tile_at(cx.gs, nx, ny)].is_water() {
							continue;
						}
						if holder_at(cx.gs, nx, ny, -1, true) != -1 {
							continue;
						}
						if draw(cx.gs, left.max(1) as u32) == 0 {
							continue;
						}
						r#type = cx.gs.scenario.rules.basic_barbarian;
						let made = Leader::spawn_unit(
							cx,
							0,
							r#type,
							nx,
							ny,
							tribe,
							NONE as i32,
							0,
							0,
							NONE as i32,
						);
						let Some(made) = made else {
							continue;
						};
						cx.gs.units[made].experience = 0;
						spawned += 1;
						left -= 1;
						cx.ui.redraw_explored_tile(cx.gs, cx.es, nx, ny);
					}
					if spawned == 0 {
						kind = Leader::roll_goody_hut_outcome(cx.gs, player_);
						continue;
					}
					sound(cx, player_, SOUND_HUT);
					let id = id_of(cx.gs);
					let name = type_name(cx.gs, r#type);
					message(cx, id, tribe, outcome::BARBARIANS, HutValue::Text(&name));
					break;
				}
				_ => {}
			}
		}
	}

	/// A hut taken by `unit` (none: a city's), off its tile, unless the
	/// player is the barbarians.
	pub fn goody_hut(cx: &mut Cx<'_>, player_: i32, x: i32, y: i32, unit: Option<UnitRef>) {
		if player(cx.gs, player_ as u32).id == 0 {
			return;
		}
		let t = tile_at(cx.gs, x, y);
		Tile::clear_flags(cx, t, 0, HUT_BIT, -1, -1);
		if on_screen(cx, x, y) && screen_explored(cx, x, y) {
			cx.ui.redraw_explored_tile(cx.gs, cx.es, x, y);
		}
		let kind = if unit.is_some() {
			Leader::roll_goody_hut_outcome(cx.gs, player_)
		} else {
			outcome::CITY
		};
		Leader::apply_goody_hut_outcome(cx, player_, x, y, kind, unit);
		if player(cx.gs, player_ as u32).id == cx.ui.screen_player() {
			update_build_music(cx);
		}
	}

	/// A barbarian camp taken: its gold, the screen player told by the
	/// tribe's name, and the camp gone with its tribe free. A camp whose
	/// tribe is past the tribes, of an edited scenario's map, has no name
	/// and frees none.
	pub fn capture_barbarian_camp(cx: &mut Cx<'_>, player_: i32, x: i32, y: i32) {
		let q = &mut cx.gs.players[player_ as u32 as usize];
		let gold = q.gold_key + q.gold_rest + CAMP_GOLD;
		q.set_treasury(gold);
		if cx.ui.screen_player() == player(cx.gs, player_ as u32).id {
			let tribe = cx.gs.tiles[tile_at(cx.gs, x, y)].barbarian_camp_id() as i16;
			let name = scenario::civilization(cx.gs, 0)
				.city_names
				.as_ref()
				.and_then(|names| names.get(tribe as u16 as usize))
				.map(|name| name.text.view().to_vec())
				.unwrap_or_default();
			text_param(cx, 0, &name);
			cx.ui
				.map_message(cx.gs, cx.es, x, y, STR_CAPTURE_BARBARIAN, 0);
			play_civ_sound(cx, SOUND_GOLD);
		}
		let t = tile_at(cx.gs, x, y);
		Tile::clear_flags(cx, t, 0, CAMP_BIT, -1, -1);
		let tribe = cx.gs.tiles[tile_at(cx.gs, x, y)].barbarian_camp_id() as i16;
		if let Some(in_use) = cx
			.gs
			.game
			.barbarian_tribes_in_use
			.get_mut(i32::from(tribe) as u32 as usize)
		{
			*in_use = 0;
		}
		let t = tile_at(cx.gs, x, y);
		cx.gs.tiles[t].set_barbarian_camp_id(-1);
		if on_screen(cx, x, y) && screen_explored(cx, x, y) {
			cx.ui.redraw_map();
		}
	}

	/// A unit of a type at its capital, in a flag game; a point for a
	/// player without cities. A player outside the 32, the player of a race
	/// that none plays (GameRace::player's -1), is in no game.
	pub fn spawn_at_capital(cx: &mut Cx<'_>, player_: i32, r#type: i32) {
		let Some(p) = cx.gs.players.get(player_ as u32 as usize) else {
			return;
		};
		let (id, cities, capital) = (p.id, p.city_count, p.capital);
		let game = &cx.gs.game;
		if game.active_players & bit(id) == 0 || game.flags & FLAG_GAMES == 0 {
			return;
		}
		if cities <= 0 {
			cx.gs.players[player_ as usize].victory_points[1] += 1;
			return;
		}
		// A player whose capital was taken has none until it builds a
		// palace; the original reads the city list's null.
		let Some(capital) = find_city(cx.gs, capital) else {
			return;
		};
		let (cx_, cy_) = (
			i32::from(cx.gs.cities[capital].x),
			i32::from(cx.gs.cities[capital].y),
		);
		Leader::spawn_unit(
			cx,
			player_,
			r#type,
			cx_,
			cy_,
			NONE as i32,
			NONE as i32,
			0,
			0,
			NONE as i32,
		);
	}

	/// From a random type on (the game's draw of the count), each type in
	/// steps of 3 (or 1 where 3 divides the count): one not of ability 0 that
	/// the barbarians and the player's civilization have, of the tile's class
	/// (sea on water), of the player's era (a type without a tech of the
	/// first), and that every other player in the game has or can build. The
	/// count where none is.
	pub fn determine_goody_unit(gs: &mut GameState, player_: i32, x: i32, y: i32) -> i32 {
		let map = &gs.scenario.map;
		let index = ((((map.width >> 1) as u32).wrapping_mul(y as u32)
			+ (((x as u32) & 0xFFFF) >> 1))
			& 0xFFFF) as i32;
		let cls = i32::from(gs.tiles[map.tile(gs, index)].is_water());
		let count = gs.scenario.unit_type_count;
		let step = if count % 3 != 0 { 3 } else { 1 };
		let mut t = gs.game.random.draw(count as u32) & 0xffff;
		let (race, era) = (
			player(gs, player_ as u32).race,
			player(gs, player_ as u32).era,
		);
		for _ in 0..count {
			let r#type = scenario::unit_type(gs, t);
			let tech = r#type.required_tech;
			let fits = !r#type.has_ability(0)
				&& r#type.available_to & 1 != 0
				&& gs.unit_available_to(t, race)
				&& r#type.unit_class == cls
				&& era
					== if tech == -1 {
						0
					} else {
						scenario::tech(gs, tech).era
					};
			if fits {
				let (mut players, mut have) = (0, 0);
				for k in 1..Leader::COUNT {
					let q = player(gs, k);
					if gs.game.active_players & (1u32 << (q.id as u32 & 31)) == 0 {
						continue;
					}
					players += 1;
					let n = q
						.unit_type_counts
						.as_ref()
						.expect("a player's counts of unit types")[t as usize];
					if n > 0 {
						have += i32::from(n);
					} else if Leader::can_build_unit(gs, k as i32, t, false) {
						have += 1;
					}
				}
				if have >= players && players > 0 {
					return t;
				}
			}
			t = ((t as u32).wrapping_add(step as u32) as i32) % count;
		}
		count
	}

	/// `depth` plus the longest chain of prerequisites under a tech: `depth`
	/// itself for a tech outside the scenario's, such as none (-1).
	pub fn tech_chain_depth(gs: &GameState, tech: i32, depth: i32) -> i32 {
		if tech < 0 || tech >= gs.scenario.tech_count {
			return depth;
		}
		chain_depth(gs, scenario::tech(gs, tech).prerequisites, depth + 1)
	}
}

impl Unit {
	/// Whether it can pillage (x, y), having not attacked or with blitz, of a
	/// tile without a city or colony that has an improvement to take.
	pub fn can_pillage(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> bool {
		if gs.units[unit].status & HAS_ATTACKED != 0
			&& !type_or_army_has(gs, unit, UnitPrototype::BLITZ)
		{
			return false;
		}
		let tile = &gs.tiles[tile_at(gs, x, y)];
		if tile.has_city() || tile.has_colony() {
			return false;
		}
		// The buildings alone (airfield, radar tower, outpost) leave nothing to
		// pillage.
		tile.overlays(0) & PILLAGEABLE != 0
	}

	/// Its pillage of (x, y), or with `bombard` its bombard where the roll
	/// wins, of the player's: one kind of improvement off it.
	pub fn destroy_tile_improvements(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		bombard: bool,
		x: i32,
		y: i32,
		player_: i32,
	) {
		let map_message =
			|cx: &mut Cx<'_>, key: &[u8]| cx.ui.map_message(cx.gs, cx.es, x, y, key, 1);
		let is_air =
			|gs: &GameState| scenario::unit_type(gs, gs.units[unit].r#type).unit_class == AIR;
		if bombard && !BattleManager::bombard_destroy_attack(cx.gs, Some(unit), x, y) {
			Unit::draw_artillery_impact(cx, unit, x, y, false);
			let screen = cx.ui.screen_player();
			if cx.gs.units[unit].owner != screen && player_ != screen {
				return;
			}
			let own = cx.gs.units[unit].owner == screen;
			if is_air(cx.gs) {
				map_message(
					cx,
					if own {
						STR_BOMB_FAILED
					} else {
						STR_THEIR_BOMB_FAILED
					},
				);
			} else {
				map_message(
					cx,
					if own {
						STR_BOMBARD_FAILED
					} else {
						STR_THEIR_BOMBARD_FAILED
					},
				);
			}
			return;
		}
		let owner = cx.gs.units[unit].owner;
		Leader::count_aggression(cx.gs, owner, player_, AGGRESSION_PILLAGE);
		let tile: TileRef = tile_at(cx.gs, x, y);
		let overlays = |gs: &GameState| gs.tiles[tile].overlays(0);
		if cx.gs.tiles[tile].has_barricade(0) {
			// A barricade falls back to a fortress; the rest stays.
			let kept = overlays(cx.gs);
			Tile::clear_flags(cx, tile, 0, PILLAGED, x, y);
			Tile::set_flags(cx, tile, 0, (kept & !BARRICADE_BIT) | FORTRESS_BIT, x, y);
		} else if cx.gs.tiles[tile].has_railroad(cx.gs, 0) {
			Tile::clear_flags(cx, tile, 0, RAILROAD_BIT, x, y);
		} else if overlays(cx.gs) & LAND_IMPROVEMENTS != 0 {
			Tile::clear_flags(cx, tile, 0, LAND_IMPROVEMENTS, x, y);
		} else {
			if cx.gs.tiles[tile].has_airfield(0) {
				let id = cx.gs.tiles[tile].satellite_index();
				if let Some(base) = cx.gs.airbase_list.object(i32::from(id)) {
					crate::tile::MapBuilding::remove_airbase(cx, base, true);
				}
			}
			if cx.gs.tiles[tile].has_outpost(0) {
				Civ3World::clear_outpost(cx, x, y);
			}
			if cx.gs.tiles[tile].has_radar(0) {
				Civ3World::clear_tower(cx, x, y);
			}
			Tile::clear_flags(cx, tile, 0, PILLAGED, x, y);
		}
		let owner_id = player(cx.gs, owner as u32).id;
		if cx.gs.tiles[tile_at(cx.gs, x, y)].explored & bit(owner_id) != 0 {
			Leader::reveal_tile(cx, owner, x, y);
		}
		Unit::draw_artillery_impact(cx, unit, x, y, true);
		let screen = cx.ui.screen_player();
		if (owner == screen || player_ == screen) && bombard {
			let own = owner == screen;
			if is_air(cx.gs) {
				map_message(
					cx,
					if own {
						STR_BOMB_SUCCEEDED
					} else {
						STR_THEIR_BOMB_SUCCEEDED
					},
				);
			} else {
				map_message(
					cx,
					if own {
						STR_BOMBARD_SUCCEEDED
					} else {
						STR_THEIR_BOMBARD_SUCCEEDED
					},
				);
			}
		}
		if player_ > 0 && player_ != owner && player_ == cx.ui.screen_player() {
			let screen = cx.ui.screen_player();
			let near = nearest_city(
				cx.gs,
				x,
				y,
				NONE as i32,
				NONE as i32,
				NONE as i32,
				screen,
				None,
			);
			if let Some(near) = near {
				let noun = Leader::civ_noun(cx, owner);
				text_param(cx, 0, &noun);
				let name = cx.gs.cities[near].name.view().to_vec();
				text_param(cx, 1, &name);
				let adjective = Leader::civ_adjective(cx.gs, owner);
				text_param(cx, 2, &adjective);
				map_message(
					cx,
					if bombard {
						STR_HAVE_ARTY_DESTROYED
					} else {
						STR_HAVE_DESTROYED
					},
				);
			}
		}
		if on_screen(cx, x, y) && screen_explored(cx, x, y) {
			cx.ui.redraw_map();
		}
		if bombard
			&& scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).creates_craters != 0
			&& overlays(cx.gs) & PILLAGED == 0
		{
			let with_craters = overlays(cx.gs) | CRATERS_BIT;
			Tile::set_flags(cx, tile, 0, with_craters, x, y);
		}
	}

	/// Its pillage of (x, y), or with `bombard` its bombard of a tile without
	/// units (unit_attack_tile): none of a city or colony; war on the tile's
	/// owner confirmed and declared, or outside anyone's territory an incident
	/// counted by each player whose territory is near; an aircraft's flight
	/// over it and its animation, or the attack's where the screen player sees
	/// it; the attack and its moves; then the tile's improvements destroyed (a
	/// network game's host sends it), or with none only the animation.
	pub fn attack_tile(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32, bombard: bool) {
		let tile = tile_at(cx.gs, x, y);
		if cx.gs.tiles[tile].has_city() || cx.gs.tiles[tile].has_colony() {
			return;
		}
		let territory = i32::from(cx.gs.tiles[tile].territory());
		let owner = cx.gs.units[unit].owner;
		if territory > 0 {
			if !is_multiplayer(cx.gs) && !Unit::act_of_aggression(cx, unit, territory, true) {
				return;
			}
			if is_multiplayer(cx.gs)
				&& cx.gs.game.human_players & bit(player(cx.gs, owner as u32).id) != 0
			{
				Leader::declare_war(cx, owner, territory, 0);
			}
			Unit::do_act_of_aggression(cx, unit, territory, true);
		} else {
			// Outside anyone's territory, each player near the tile counts it.
			for player_slot in 1..Leader::COUNT as i32 {
				if cx.gs.game.active_players & bit(player(cx.gs, player_slot as u32).id) == 0
					|| player_slot == owner
				{
					continue;
				}
				if Civ3World::on_or_adjacent_to_territory(cx.gs, x, y, player_slot) {
					cx.gs.players[player_slot as usize].relations[owner as u32 as usize]
						[Leader::INCIDENTS as usize] += 1;
				}
			}
		}
		let kind = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class;
		if kind == AIR && Unit::try_flying_over_tile(cx, unit, x, y) {
			return;
		}
		if kind == AIR {
			if cx.ui.watches(cx.gs, x, y, unit) {
				Unit::draw_bombing_run(cx, unit, x, y);
			}
		} else {
			let screen = cx.ui.screen_player();
			if is_multiplayer(cx.gs) {
				cx.gs.game.debug_bits &= !0x0c;
			}
			let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
			let seen = cx.gs.game.debug_bits & 8 != 0
				|| Leader::sees_tile(cx.gs, screen, ux, uy)
				|| player(cx.gs, screen as u32).contact[owner as u32 as usize]
					& Leader::MILITARY_MAP
					!= 0;
			if seen
				&& Game::preferences_for(cx.gs, kind) & Game::ANIMATE_BATTLES != 0
				&& !is_multiplayer(cx.gs)
			{
				cx.ui.show_tile(cx.gs, cx.es, x, y);
				cx.gs.units[unit].animating_action = 1;
				let facing = direction(cx.gs, x - ux, y - uy);
				Unit::draw_artillery_attack(cx, unit, facing);
				cx.gs.units[unit].animating_action = 0;
			}
		}
		// It spends all its moves on a barricade and a road move's elsewhere;
		// an army spends them only on a barricade.
		let barricade = |gs: &GameState| gs.tiles[tile].has_barricade(0);
		if !type_has(cx.gs, cx.gs.units[unit].r#type, UnitPrototype::ARMY) || barricade(cx.gs) {
			cx.gs.units[unit].status |= HAS_ATTACKED;
			if barricade(cx.gs) {
				cx.gs.units[unit].moves_used = Unit::max_move_points(cx.gs, unit);
			} else {
				cx.gs.units[unit].moves_used += cx.gs.scenario.rules.road_movement_rate;
			}
		}
		if cx.gs.tiles[tile].overlays(0) & PILLAGED == 0 {
			Unit::draw_artillery_impact(cx, unit, x, y, false);
			return;
		}
		if !is_multiplayer(cx.gs) {
			Unit::destroy_tile_improvements(cx, unit, bombard, x, y, territory);
			return;
		}
		if is_multiplayer_host(cx.gs) {
			let id = cx.gs.units[unit].id;
			cx.ui
				.send_complete_bombard(cx.gs, cx.es, id, u8::from(bombard), x, y, territory);
		}
	}

	/// The units of `player` on (x, y) its battle's win captures or destroys;
	/// whether none were.
	pub fn capture_units(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32, player_: i32) -> bool {
		// The player of a race, the whole of eax but in a flag's return,
		// which takes its low byte.
		let race_player = |gs: &GameState, race: i32| scenario::civilization(gs, race).player(gs);
		let princess_player = |gs: &GameState, other_unit: UnitRef| {
			let race = i32::from(gs.units[other_unit].princess_race);
			if race == -1 {
				-1
			} else {
				i32::from(race_player(gs, race) as i8)
			}
		};
		let flag = |gs: &GameState, other_unit: UnitRef| {
			Unit::has_ability(gs, other_unit, UnitPrototype::FLAG_UNIT as i32)
		};
		let spawn = |cx: &mut Cx<'_>, owner: i32, r#type: i32, race: i32| {
			Leader::spawn_unit(
				cx,
				owner,
				r#type,
				x,
				y,
				NONE as i32,
				NONE as i32,
				1,
				0,
				race,
			)
		};
		// 0x005b70b3 pushes the race's full player result. The other two
		// paths push the attacker's owner dword (0x005b7154, 0x005b7818).
		let replay = |gs: &mut GameState, who: i32| {
			let (ux, uy) = (gs.units[unit].x, gs.units[unit].y);
			ReplaySystem::log_replay_event(gs, REPLAY_FLAG, who, ux, uy, None, 0);
		};
		let at_capital = |cx: &mut Cx<'_>, who: i32, r#type: i32| {
			Leader::spawn_at_capital(cx, who, r#type);
		};
		// The battle's animation of a unit of a kind, where the screen player
		// watches: the network game's queue, or played here with the unit
		// facing the attacker.
		let animate = |cx: &mut Cx<'_>, other_unit: UnitRef, kind: u32| {
			if is_multiplayer(cx.gs) {
				let id = cx.gs.units[other_unit].id;
				let now = civ3_core::timer::milliseconds();
				mp::queue_animation(cx.gs, id, kind as i32, -1, now, !0, !0, !0, 0);
				return;
			}
			let (vx, vy) = (cx.gs.units[other_unit].x, cx.gs.units[other_unit].y);
			cx.ui.show_tile(cx.gs, cx.es, vx, vy);
			cx.ui.set_animating(true);
			cx.gs.units[other_unit].animating_action = 1;
			let facing = direction(cx.gs, cx.gs.units[unit].x - vx, cx.gs.units[unit].y - vy);
			cx.gs.units[other_unit].animation.status.required_direction = facing;
			cx.ui
				.play_unit(cx.gs, cx.es, other_unit, kind as i32, false);
			cx.gs.units[other_unit].animating_action = 0;
			cx.ui.set_animating(false);
		};
		let watched = |cx: &Cx<'_>, other_unit: UnitRef, art: bool| {
			let (vx, vy) = (cx.gs.units[other_unit].x, cx.gs.units[other_unit].y);
			let class = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class;
			screen_sees(cx, vx, vy)
				&& Game::preferences_for(cx.gs, class) & Game::ANIMATE_BATTLES != 0
				&& (!art || {
					let info = cx.gs.units[other_unit]
						.animation
						.info
						.expect("a unit's animation has its art");
					cx.es.unit_type_arts[info].anim_exists(KIND_CAPTURED) as u8 != 0
				})
		};
		let mut nothing_captured = true;
		let mut dying: Option<UnitRef> = None;
		// The flags of a flag game the units of `player` carry go home.
		if cx.gs.game.flags & FLAG_GAMES != 0 {
			walk_each(cx, x, y, &mut |cx, id| {
				let Some(other_unit) = find_unit(cx.gs, id) else {
					return;
				};
				if cx.gs.units[other_unit].owner != player_
					|| cx.gs.units[other_unit].princess_race == -1
				{
					return;
				}
				if cx.gs.tiles[tile_at(cx.gs, x, y)].is_water() {
					let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
					// 0x005b6e33 sign-extends the captive player's byte before the
					// push.
					let who = princess_player(cx.gs, other_unit);
					ReplaySystem::log_replay_event(cx.gs, REPLAY_FLAG, who, ux, uy, None, 0);
					let r#type = cx.gs.units[other_unit].princess_type;
					let who = princess_player(cx.gs, other_unit);
					at_capital(cx, who, i32::from(r#type));
				} else {
					let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
					let princess_type = i32::from(cx.gs.units[other_unit].princess_type);
					let made = Leader::spawn_unit(
						cx,
						player_,
						princess_type,
						ux,
						uy,
						NONE as i32,
						NONE as i32,
						1,
						0,
						NONE as i32,
					);
					if let Some(made) = made {
						cx.gs.units[made].race = i32::from(cx.gs.units[other_unit].princess_race);
					}
				}
				cx.gs.units[other_unit].princess_race = -1;
				cx.gs.units[other_unit].princess_type = -1;
			});
		}
		let mut several_captured = false;
		let mut several_destroyed = false;
		// The type of the first unit captured and of the first destroyed.
		let mut captured = None;
		let mut destroyed = None;
		walk_each(cx, x, y, &mut |cx, id| {
			let Some(target_unit) = find_unit(cx.gs, id) else {
				return;
			};
			let u_owner = cx.gs.units[unit].owner;
			if cx.gs.units[target_unit].owner != player_ || u_owner == player_ {
				return;
			}
			if Unit::defence_strength(cx.gs, target_unit) != 0
				&& scenario::unit_type(cx.gs, cx.gs.units[target_unit].r#type).unit_class != AIR
			{
				return;
			}
			let mut count_captured = |r#type: i32| {
				if captured.is_none() {
					captured = Some(r#type);
				} else {
					several_captured = true;
				}
			};
			// A capture into units of the attacker's: of the unit's type, or the
			// RULE section's captured unit for each of its population cost.
			let (v_type, v_race, v_owner) = (
				cx.gs.units[target_unit].r#type,
				cx.gs.units[target_unit].race,
				cx.gs.units[target_unit].owner,
			);
			let mut capture = |cx: &mut Cx<'_>, art: bool, count_captured: &mut dyn FnMut(i32)| {
				nothing_captured = false;
				count_captured(v_type);
				if watched(cx, target_unit, art) {
					animate(cx, target_unit, KIND_CAPTURED);
				}
				spawn(cx, u_owner, v_type, v_race);
			};
			'outcome: {
				if u_owner == 0 {
					break 'outcome;
				}
				let game_flags = cx.gs.game.flags;
				let water = cx.gs.tiles[tile_at(cx.gs, x, y)].is_water();
				if water && scenario::unit_type(cx.gs, v_type).unit_class != UnitPrototype::SEA {
					if game_flags & FLAG_GAMES == 0 || !flag(cx.gs, target_unit) {
						break 'outcome;
					}
					let who = race_player(cx.gs, v_race);
					replay(cx.gs, who);
					let who = race_player(cx.gs, v_race);
					at_capital(cx, who, v_type);
					break 'outcome;
				}
				if game_flags & CAPTURE_THE_FLAG != 0 && flag(cx.gs, target_unit) {
					if v_race == player(cx.gs, u_owner as u32).race
						&& cx.gs.scenario.game_setup.capture_any_flag == 0
					{
						replay(cx.gs, u_owner);
						at_capital(cx, u_owner, v_type);
						break 'outcome;
					}
					capture(cx, true, &mut count_captured);
					break 'outcome;
				}
				if game_flags & RETURN_THE_FLAG != 0 && flag(cx.gs, target_unit) {
					if cx.gs.scenario.game_setup.capture_any_flag == 0 {
						let gs = &*cx.gs;
						let setup = &gs.scenario.game_setup;
						let alliance = |player_slot: i32| {
							setup.civ_alliance(player(gs, player_slot as u32).race)
						};
						let same = if alliance(v_owner) == 0 {
							player(gs, v_owner as u32).race == player(gs, u_owner as u32).race
						} else {
							let theirs = player(gs, v_owner as u32).race;
							let ours = alliance(u_owner);
							setup.civ_alliance(theirs) == ours
						};
						if !same {
							replay(cx.gs, u_owner);
							at_capital(cx, v_owner, v_type);
							break 'outcome;
						}
					}
					capture(cx, true, &mut count_captured);
					break 'outcome;
				}
				if Unit::defence_strength(cx.gs, target_unit) != 0 {
					break 'outcome;
				}
				let population_cost = scenario::unit_type(cx.gs, v_type).population_cost;
				if population_cost > 0 {
					nothing_captured = false;
					if watched(cx, target_unit, false) {
						animate(cx, target_unit, KIND_CAPTURED);
					}
					for _ in 0..population_cost {
						count_captured(v_type);
						let captured_unit = cx.gs.scenario.rules.captured_unit;
						spawn(cx, u_owner, captured_unit, v_race);
					}
					break 'outcome;
				}
				if !Leader::can_build_unit(cx.gs, u_owner, v_type, false) {
					break 'outcome;
				}
				if type_or_army_has(cx.gs, target_unit, UnitPrototype::NUCLEAR)
					|| type_has(cx.gs, v_type, UnitPrototype::ARMY)
					|| Unit::has_ability(cx.gs, target_unit, UnitPrototype::GREAT_LEADER as i32)
				{
					break 'outcome;
				}
				capture(cx, true, &mut count_captured);
			}
			// What follows each: a flag of the barbarians' back at its
			// civilization's capital, the count of what was destroyed, its
			// death's animation and the unit's end.
			let game_flags = cx.gs.game.flags;
			if u_owner == 0
				&& game_flags & FLAG_GAMES != 0
				&& flag(cx.gs, target_unit)
				&& cx.gs.scenario.game_setup.respawn_flag_units == 1
			{
				let who = race_player(cx.gs, v_race);
				at_capital(cx, who, v_type);
			}
			if destroyed.is_none() {
				if game_flags & FLAG_GAMES == 0 || !flag(cx.gs, target_unit) {
					destroyed = Some(v_type);
				}
			} else {
				several_destroyed = true;
			}
			let (vx, vy) = (cx.gs.units[target_unit].x, cx.gs.units[target_unit].y);
			let class = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class;
			let shown = screen_sees(cx, vx, vy)
				&& captured.is_none()
				&& !type_or_army_has(cx.gs, target_unit, UnitPrototype::NUCLEAR)
				&& !type_or_army_has(cx.gs, target_unit, UnitPrototype::TACTICAL_MISSILE)
				&& Game::preferences_for(cx.gs, class) & Game::ANIMATE_BATTLES != 0;
			if is_multiplayer(cx.gs) {
				if let Some(dying) = dying {
					let id = cx.gs.units[dying].id;
					let now = civ3_core::timer::milliseconds();
					mp::queue_animation(cx.gs, id, KIND_DEATH as i32, u_owner, now, !0, !0, !0, 0);
				}
				dying = Some(target_unit);
			} else if shown {
				cx.ui.show_tile(cx.gs, cx.es, vx, vy);
				cx.ui.set_animating(true);
				cx.gs.units[target_unit].animating_action = 1;
				let facing = direction(cx.gs, cx.gs.units[unit].x - vx, cx.gs.units[unit].y - vy);
				cx.gs.units[target_unit].animation.status.required_direction = facing;
				cx.ui
					.play_unit(cx.gs, cx.es, target_unit, KIND_DEATH as i32, false);
				cx.gs.units[target_unit].animating_action = 0;
				cx.ui.set_animating(false);
			}
			Leader::count_aggression(cx.gs, u_owner, v_owner, 1);
			if !is_multiplayer(cx.gs) {
				Unit::kill(
					cx,
					target_unit,
					u_owner,
					false,
					false,
					false,
					false,
					false,
					false,
				);
			}
		});
		let u_owner = cx.gs.units[unit].owner;
		if is_multiplayer(cx.gs) {
			if let Some(dying) = dying {
				let now = civ3_core::timer::milliseconds();
				let (ux, uy, u_id) = (
					cx.gs.units[unit].x,
					cx.gs.units[unit].y,
					cx.gs.units[unit].id,
				);
				let facing =
					direction(cx.gs, cx.gs.units[dying].x - ux, cx.gs.units[dying].y - uy) as u32;
				let id = cx.gs.units[dying].id;
				mp::queue_animation(
					cx.gs,
					id,
					KIND_DEATH as i32,
					u_owner,
					now,
					2,
					u_id as u32,
					facing,
					0,
				);
				nothing_captured = false;
			} else if is_multiplayer_host(cx.gs) {
				if let Some(city) = city_at(cx.gs, x, y)
					&& let Some(listed) = cx.gs.city_list.object(cx.gs.cities[city].id)
				{
					// The flags hold the 512 cities a game may have.
					let id = cx.gs.cities[listed].id;
					if let Some(f) = cx.gs.mp_peer.city_flags.get_mut(id as u32 as usize) {
						*f = 0;
					}
				}
				let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
				let facing = direction(cx.gs, x - ux, y - uy) as u32;
				cx.ui
					.send_move_ignore_blitz(cx.gs, cx.es, unit, facing as i32);
				nothing_captured = false;
			}
		}
		// The messages: the screen player's units captured or destroyed, or
		// those its own captured.
		let message = |cx: &mut Cx<'_>, key: &[u8], hidden: bool| {
			cx.ui
				.map_message(cx.gs, cx.es, x, y, key, i32::from(hidden));
		};
		let name_param = |cx: &mut Cx<'_>, r#type: i32| {
			let name = type_name(cx.gs, r#type);
			text_param(cx, 0, &name);
		};
		let screen = cx.ui.screen_player();
		if player_ == screen {
			if let Some(captured) = captured {
				if several_captured {
					let hidden = !screen_sees(cx, x, y);
					message(cx, STR_UNITS_CAPTURED, hidden);
				} else {
					name_param(cx, captured);
					let hidden = !screen_sees(cx, x, y);
					message(cx, STR_UNIT_CAPTURED, hidden);
				}
			} else if let Some(destroyed) = destroyed {
				if several_destroyed {
					let hidden = !screen_sees(cx, x, y);
					message(cx, STR_UNITS_DESTROYED, hidden);
				} else {
					name_param(cx, destroyed);
					let hidden = !screen_sees(cx, x, y);
					message(cx, STR_UNIT_DESTROYED, hidden);
				}
			}
		} else if u_owner == screen
			&& let Some(captured) = captured
		{
			if several_captured {
				message(cx, STR_THEIR_UNITS_CAPTURED, false);
			} else {
				name_param(cx, captured);
				message(cx, STR_THEIR_UNIT_CAPTURED, false);
			}
		}
		nothing_captured
	}
}

/// The walk of the units on (x, y), each id as the walk reaches it: the
/// walk's next slot moves on with each call of `each`'s own changes to the
/// tile's units.
fn walk_each(cx: &mut Cx<'_>, x: i32, y: i32, each: &mut dyn FnMut(&mut Cx<'_>, i32)) {
	if !cx.gs.scenario.map.in_bounds(x, y) {
		return;
	}
	let mut next = 0;
	let tile = tile_at(cx.gs, x, y);
	let mut id = Stack { next: &mut next }.first(cx.gs, tile);
	while id != -1 {
		each(cx, id);
		id = Stack { next: &mut next }.after(cx.gs);
	}
}

#[cfg(test)]
mod tests {
	use std::fmt::Write;

	use civ3_engine::state::EngineState;

	use super::*;
	use crate::biq::civilization::GameRace;
	use crate::biq::tech::Tech;

	/// Expected sequences of 24 consecutive hut outcomes per difficulty, trait,
	/// and no-cities flag combination.
	const EXPECTED_KINDS: &str = include_str!("tests/hut_kinds.txt");

	#[test]
	fn hut_kinds_match_expected() {
		let mut es = Box::new(EngineState::new());
		let mut gs = GameState::new(&mut es);
		gs.scenario.civilizations = Some(vec![GameRace::default(), GameRace::default()]);
		gs.scenario.civilization_count = 2;
		gs.players[1].race = 1;
		let mut out = String::new();
		for flags in [0u32, 0x400] {
			gs.game.flags = flags;
			for traits in [0u32, 4] {
				gs.scenario.civilizations.as_mut().unwrap()[1].traits = traits;
				for d in -1i32..=9 {
					gs.players[1].difficulty = d;
					gs.game.random.state = 12345u32
						.wrapping_add((d as u32).wrapping_mul(7))
						.wrapping_add(traits);
					write!(out, "hut {flags} {traits} {d}:").unwrap();
					for _ in 0..24 {
						write!(out, " {}", Leader::roll_goody_hut_outcome(&mut gs, 1)).unwrap();
					}
					writeln!(out, " {}", gs.game.random.state).unwrap();
				}
			}
		}
		assert_eq!(out, EXPECTED_KINDS);
	}

	/// Checks prerequisite chain depths on a small tech tree, including an
	/// out-of-range tech index.
	#[test]
	fn tech_chains_match_expected() {
		let mut es = Box::new(EngineState::new());
		let mut gs = GameState::new(&mut es);
		let prerequisites = [
			[-1, -1, -1, -1],
			[0, -1, -1, -1],
			[1, 0, -1, -1],
			[2, 1, -1, 9],
			[3, 2, 0, -1],
			[-1, -1, -1, -1],
		];
		gs.scenario.techs = Some(
			prerequisites
				.iter()
				.map(|&p| Tech {
					prerequisites: p,
					..Tech::default()
				})
				.collect(),
		);
		gs.scenario.tech_count = 6;
		let mut depths = Vec::new();
		for t in -1..=6 {
			for d in [0, 1, 5] {
				depths.push(Leader::tech_chain_depth(&gs, t, d));
			}
		}
		assert_eq!(
			depths,
			[
				0, 1, 5, 1, 2, 6, 2, 3, 7, 3, 4, 8, 4, 5, 9, 5, 6, 10, 1, 2, 6, 0, 1, 5
			]
		);
	}
}
