//! What a unit finds on a tile it enters and what it takes off one: a
//! goody hut and its outcome, a barbarian camp, a flag's unit back at its
//! capital, the units a battle's winner captures or destroys, and a
//! pillage or bombard.
//!
//! neighbor_offset's offsets and the hut's flag of its outcome are locals.

use civ3_base::x86::bit;
use civ3_engine::graphics::snippets::text_param_string;

use crate::audio_policy::{map_music_next_track, play_sound_effect};
use crate::biq::unit_type::UnitType;
use crate::city::City;
use crate::fighter::Fighter;
use crate::game::Game;
use crate::interface::HutValue;
use crate::map::Map;
use crate::map::map::{city_at, neighbor_offset};
use crate::map::map_queries::{direction, nearest_city};
use crate::map::occupancy::holder_at;
use crate::map::{Tile, TileRef};
use crate::net::multiplayer::{is_multiplayer, is_multiplayer_host};
use crate::player::Player;
use crate::replay::Replay;
use crate::source_literals::{
	str_bomb_failed, str_bombard_failed, str_their_bomb_failed, str_their_bombard_failed,
};
use crate::state::map::tile_at;
use crate::state::units::Stack;
use crate::state::{Cx, GameState, find_city, find_unit, player, scenario};
use crate::unit::animation_queue as mp;
use crate::unit::{Unit, UnitRef};

civ3_base::literal!(hut_odds: [i32; 63] = [
	2, 2, 2, 1, 1, 1, 0, 0, 0, //
	9, 8, 7, 5, 4, 3, 1, 0, 0, //
	12, 11, 9, 7, 6, 4, 2, 1, 0, //
	15, 14, 11, 9, 8, 5, 3, 1, 0, //
	17, 16, 13, 11, 10, 6, 4, 2, 1, //
	19, 18, 15, 13, 12, 7, 5, 3, 2, //
	3, 7, 7, 7, 7, 7, 7, 7, 7,
]);

civ3_base::string!(str_bomb_succeeded = b"BOMBSUCCEEDED");
civ3_base::string!(str_bombard_succeeded = b"BOMBARDSUCCEEDED");
civ3_base::string!(str_capture_barbarian = b"CAPTURE_BARBARIAN");
civ3_base::string!(str_have_arty_destroyed = b"HAVEARTYDESTROYED");
civ3_base::string!(str_have_destroyed = b"HAVEDESTROYED");
civ3_base::string!(str_their_bomb_succeeded = b"THEIRBOMBSUCCEEDED");
civ3_base::string!(str_their_bombard_succeeded = b"THEIRBOMBARDSUCCEEDED");
civ3_base::string!(str_their_unit_captured = b"THEIRUNITCAPTURED");
civ3_base::string!(str_their_units_captured = b"THEIRUNITSCAPTURED");
civ3_base::string!(str_unit_captured = b"UNITCAPTURED");
civ3_base::string!(str_unit_destroyed = b"UNITDESTROYED");
civ3_base::string!(str_units_captured = b"UNITSCAPTURED");
civ3_base::string!(str_units_destroyed = b"UNITSDESTROYED");

const none: u32 = 0xFFFF_FFFF;
/// The hut's outcomes (player_hut_kind's kinds): gold, a map of the land
/// around, a city, nothing, the settler of start_unit_1, a unit, a tech,
/// barbarians.
mod outcome {
	pub const gold: i32 = 0;
	pub const map_around: i32 = 1;
	pub const city: i32 = 2;
	pub const nothing: i32 = 3;
	pub const settler: i32 = 4;
	pub const unit: i32 = 5;
	pub const tech: i32 = 6;
	pub const barbarians: i32 = 7;
}
/// The game's flag that keeps huts from giving cities [guess: its name].
const no_hut_cities: u32 = 0x400;
/// The flags of the scenario's flag games (capture the flag, return it).
const flag_games: u32 = 0x24000;
/// The civilizations' trait the hut asks of [guess: expansionist], by its
/// has_trait (vtable slot 0).
const trait_2: i32 = 2;
/// The hut's draws: of the kind, by 20, the tribe, by 15 of a culture
/// group, a tech's chance, by 100, the land's tiles revealed and a city's
/// people added, by 4.
const kind_draw: u32 = 20;
const tribes_per_group: u32 = 15;
const tech_draw: u32 = 100;
const map_draw: u32 = 4;
const people_draw: u32 = 4;
/// The tribe of none.
const no_tribe: i32 = 0x4b;
/// The gold of a hut before and from the 50th turn, and a camp's.
const early_gold: i32 = 25;
const late_gold: i32 = 50;
const late_turn: i32 = 50;
const camp_gold: i32 = 25;
/// The sounds of a hut's gold and of the rest (play_sound_effect).
const sound_gold: u32 = 6;
const sound_hut: u32 = 3;
/// The tiles a map reveals: neighbor_offset's 1 to 0x4c; the terrain of the
/// coast it reveals off the landmass too.
const map_tiles: i32 = 0x4d;
const coast: i32 = 0xb;
/// The cities' least turn for a hut's city to grow, and the least distance
/// in moves of the nearest city for a city, of barbarians.
const city_unknown_least: i32 = 4;
const barbarian_city_distance: i32 = 2;
/// The barbarians' units a hut may spawn.
const barbarian_units: i32 = 4;
/// The hut's techs: the eras it gives, the depth of their prerequisites.
const most_tech_era: i32 = 1;
const most_depth: i32 = 4;
const least_depth: i32 = -9999;
/// The tile's overlays (Tile::overlays): a goody hut, a camp, what a
/// pillage takes and what it takes of the rest, a barricade, a fortress,
/// craters; the river's bits (land improvements).
const hut_bit: u32 = 0x20;
const camp_bit: u32 = 0x80;
const pillaged: u32 = 0xf000_001f;
const pillageable: u32 = 0x1000_001f;
const land_improvements: u32 = 0xf;
const barricade_bit: u32 = 0x1000_0000;
const fortress_bit: u32 = 0x10;
const railroad_bit: u32 = 2;
const craters_bit: u32 = 0x100;
/// The game's flags of the flag games (Game::flags): capture the flag,
/// return it.
const capture_the_flag: u32 = 0x4000;
const return_the_flag: u32 = 0x20000;
/// The animations of a capture and of a death (Animation::Kind), and the
/// game's preference bit of watching them.
const kind_captured: u32 = 10;
const kind_death: u32 = 6;
const watch_captures: u32 = 0x400;
/// The replay's kind of a flag's return.
const replay_flag: u8 = 10;
const has_attacked: u32 = 4;
/// The air class, whose bombards are bombings.
const air: i32 = 2;
/// The kinds of aggression a pillage counts against a tile's owner.
const aggression_pillage: i32 = 1;

fn type_has(gs: &GameState, r#type: i32, ability: u32) -> bool {
	scenario::unit_type(gs, r#type).has_ability(ability as i32)
}
/// What the original inlines of has_ability: the unit's type's ability, or
/// that of its army's units.
fn type_or_army_has(gs: &mut GameState, u: UnitRef, ability: u32) -> bool {
	let of_army = Unit::army_type(gs, u);
	if type_has(gs, gs.units[u].r#type, ability) {
		return true;
	}
	of_army != -1 && type_has(gs, of_army, ability)
}

fn text_param(cx: &mut Cx<'_>, index: u32, text: &[u8]) {
	text_param_string(cx.es, index, text, none as i32, none as i32);
}
fn sound(cx: &mut Cx<'_>, p: i32, effect: u32) {
	if cx.ui.screen_player() == player(cx.gs, p as u32).id {
		play_sound_effect(cx, effect);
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
	let t = &cx.gs.tiles[tile_at(cx.gs, x, y)];
	(t.visible[0] | t.visible[1] | t.visible[2] | t.visible_by_recon) & bit(screen_id(cx)) != 0
}

fn draw(gs: &mut GameState, limit: u32) -> i32 {
	gs.game.random.draw(limit) & 0xffff
}
fn has_trait(gs: &GameState, p: i32, t: i32) -> bool {
	let race = player(gs, p as u32).race;
	scenario::civilization(gs, race).has_trait(t) as u8 != 0
}

/// The tribe a hut's message names: the first not in use of the 15 of the
/// player's civilization's culture group, from one drawn, or none. A tribe
/// past the game's bytes of the tribes in use, of an edited scenario's
/// culture group, is not one to name.
fn hut_tribe(gs: &mut GameState, p: i32) -> i32 {
	let from = draw(gs, tribes_per_group);
	let race = player(gs, p as u32).race;
	let base = scenario::civilization(gs, race)
		.culture_group
		.wrapping_mul(tribes_per_group as i32);
	for k in 0..tribes_per_group as i32 {
		let tribe = base + (k + from) % tribes_per_group as i32;
		let in_use = gs
			.game
			.barbarian_tribes_in_use
			.get(tribe as u32 as usize)
			.copied()
			.unwrap_or(1);
		if in_use == 0 {
			return if tribe == -1 { no_tribe } else { tribe };
		}
	}
	no_tribe
}

/// The quotient of the game's cities by the other players in it, which a
/// game of one player divides by none.
fn cities_each(gs: &GameState) -> i32 {
	let total = gs.game.city_count;
	let players = crate::city::city_queries::count_bits(gs.game.player_bits) as i32;
	if players == 1 || (total == i32::MIN && players == 0) {
		civ3_base::x86::divide_error("Player::hut_outcome");
	}
	total / (players - 1)
}

/// A unit type's name, which a message shows.
fn type_name(gs: &GameState, r#type: i32) -> Vec<u8> {
	scenario::unit_type(gs, r#type).name.view().to_vec()
}

impl Player {
	/// A goody hut's kind of outcome, by a draw of 20 against the odds of its
	/// difficulty (one less for a civilization of trait 2); none for a level
	/// outside the table.
	pub fn hut_kind(gs: &mut GameState, player_: i32) -> i32 {
		const levels: u32 = 9;
		let r = draw(gs, kind_draw);
		let level = player(gs, player_ as u32).difficulty
			+ if has_trait(gs, player_, trait_2) {
				0
			} else {
				1
			};
		if level < 0 || level >= levels as i32 {
			return outcome::nothing;
		}
		let odds = |table: u32| hut_odds.get()[(table * levels + level as u32) as usize];
		if gs.game.flags & no_hut_cities == 0 && r < odds(0) {
			return outcome::city;
		}
		if r < odds(1) {
			return outcome::tech;
		}
		if r < odds(2) {
			return outcome::gold;
		}
		if r < odds(3) {
			return outcome::settler;
		}
		if r < odds(4) {
			return outcome::map_around;
		}
		if r < odds(5) {
			return outcome::unit;
		}
		odds(6)
	}

	/// The outcome at (x, y), drawn again as long as `done` stays 0; `u` the
	/// unit that takes the hut, none for a city's.
	pub fn hut_outcome(
		cx: &mut Cx<'_>,
		player_: i32,
		x: i32,
		y: i32,
		kind: i32,
		done: &mut u8,
		u: Option<UnitRef>,
	) {
		let p = player_;
		let mut kind = kind;
		let mut dx = 0;
		let mut dy = 0;
		let again = |gs: &mut GameState, kind: &mut i32| *kind = Player::hut_kind(gs, p);
		let message = |cx: &mut Cx<'_>,
		               id: i32,
		               tribe: i32,
		               outcome: i32,
		               value: HutValue<'_>,
		               done: &mut u8| {
			cx.ui
				.hut_message(cx.gs, cx.es, id, x, y, tribe, outcome, value, 0);
			*done = 1;
		};
		let id_of = |gs: &GameState| player(gs, p as u32).id;
		let landmass = i32::from(cx.gs.tiles[tile_at(cx.gs, x, y)].get_landmass());
		cx.gs.tiles[tile_at(cx.gs, x, y)].is_water();
		nearest_city(
			cx.gs,
			x,
			y,
			id_of(cx.gs),
			landmass,
			none as i32,
			none as i32,
			None,
		);
		if cx.gs.game.flags & no_hut_cities != 0 && kind == outcome::city {
			again(cx.gs, &mut kind);
		}
		let (at, up) = (x as u32, y as u32);
		while *done == 0 {
			match kind {
				outcome::gold => {
					if cx.gs.tiles[tile_at(cx.gs, x, y)].get_resource() != -1 {
						again(cx.gs, &mut kind);
						continue;
					}
					let amount = if cx.gs.game.turn >= late_turn {
						late_gold
					} else {
						early_gold
					};
					let q = &mut cx.gs.players[p as u32 as usize];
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
					sound(cx, p, sound_gold);
					let id = id_of(cx.gs);
					let tribe = hut_tribe(cx.gs, p);
					message(
						cx,
						id,
						tribe,
						outcome::gold,
						HutValue::count(amount as u32),
						&mut *done,
					);
				}
				outcome::map_around => {
					for k in 1..map_tiles {
						neighbor_offset(k, &mut dx, &mut dy);
						let map = &cx.gs.scenario.map;
						let nx = map.wrap_x(dx + x);
						let ny = map.wrap_y(dy + y);
						if !map.in_bounds(nx, ny) {
							continue;
						}
						let t = &cx.gs.tiles[tile_at(cx.gs, nx, ny)];
						if i32::from(t.get_landmass()) != landmass && t.terrain_type() != coast {
							continue;
						}
						if draw(cx.gs, map_draw) != 0 {
							Player::reveal_tile(cx, p, nx, ny);
						}
					}
					cx.ui.redraw_sight();
					sound(cx, p, sound_hut);
					let id = id_of(cx.gs);
					let tribe = hut_tribe(cx.gs, p);
					message(
						cx,
						id,
						tribe,
						outcome::map_around,
						HutValue::count(0),
						&mut *done,
					);
				}
				outcome::city => {
					let id = id_of(cx.gs);
					let refuse = !has_trait(cx.gs, p, trait_2)
						|| player(cx.gs, p as u32).city_count > cities_each(cx.gs)
						|| cx.gs.nearest_city_distance < city_unknown_least
						|| player(cx.gs, p as u32).city_count == 0
						|| Game::city_site_value(cx.gs, at as i32, up as i32, id, false, None)
							as u32
							== 0
						|| cx.gs.game.flags & no_hut_cities != 0;
					if refuse {
						again(cx.gs, &mut kind);
						continue;
					}
					let made = Player::create_city(cx, p, x, y, -1, -1, b"", true);
					// The original reads the city's id for the network
					// game's messages before it asks whether there is one.
					if is_multiplayer(cx.gs)
						&& let Some(made) = made
					{
						let made_id = cx.gs.cities[made].id;
						cx.ui.send_city(cx.gs, cx.es, made_id, 0);
						let screen = cx.ui.screen_player();
						if i32::from(cx.gs.cities[made].owner) == screen {
							cx.ui.send_city_owner(cx.gs, cx.es, made_id, screen);
							let name = cx.gs.cities[made].name.view().to_vec();
							cx.ui.send_city_name(cx.gs, cx.es, made, &name);
						}
					}
					let Some(made) = made else {
						again(cx.gs, &mut kind);
						continue;
					};
					if cx.gs.game.turn > late_turn {
						let people = draw(cx.gs, people_draw);
						City::add_population(cx.gs, made, people, none as i32);
					}
					if on_screen(cx, x, y) && screen_explored(cx, x, y) {
						// The original's further two arguments, 3 and 0, are unread.
						cx.ui.draw_tile(cx.gs, cx.es, at as i32, up as i32);
					}
					sound(cx, p, sound_hut);
					let id = id_of(cx.gs);
					let tribe = hut_tribe(cx.gs, p);
					message(cx, id, tribe, outcome::city, HutValue::count(0), &mut *done);
				}
				outcome::nothing => {
					let id = id_of(cx.gs);
					let tribe = hut_tribe(cx.gs, p);
					message(
						cx,
						id,
						tribe,
						outcome::nothing,
						HutValue::count(0),
						&mut *done,
					);
				}
				outcome::settler => {
					let q = player(cx.gs, p as u32);
					if q.units_in_production[13] as i32 + q.units_by_strategy[13] as i32 > 0
						|| q.city_count > cities_each(cx.gs)
					{
						again(cx.gs, &mut kind);
						continue;
					}
					let start = cx.gs.scenario.rules.start_unit_1;
					let made = Player::spawn_unit(
						cx,
						p,
						start,
						at as i32,
						up as i32,
						none as i32,
						none as i32,
						0,
						0,
						none as i32,
					);
					if made.is_none() {
						again(cx.gs, &mut kind);
						continue;
					}
					sound(cx, p, sound_hut);
					let r#type = cx.gs.scenario.rules.start_unit_1;
					let tribe = hut_tribe(cx.gs, p);
					let id = id_of(cx.gs);
					let name = type_name(cx.gs, r#type);
					message(
						cx,
						id,
						tribe,
						outcome::settler,
						HutValue::text(&name),
						&mut *done,
					);
				}
				outcome::unit => {
					let r#type = Player::hut_unit_type(cx.gs, p, at as i32, up as i32);
					if r#type == cx.gs.scenario.unit_type_count {
						again(cx.gs, &mut kind);
						continue;
					}
					let made = Player::spawn_unit(
						cx,
						p,
						r#type,
						at as i32,
						up as i32,
						none as i32,
						none as i32,
						0,
						0,
						none as i32,
					);
					let Some(made) = made else {
						again(cx.gs, &mut kind);
						continue;
					};
					cx.gs.units[made].experience = 0;
					sound(cx, p, sound_hut);
					let id = id_of(cx.gs);
					let tribe = hut_tribe(cx.gs, p);
					let name = type_name(cx.gs, r#type);
					message(
						cx,
						id,
						tribe,
						outcome::unit,
						HutValue::text(&name),
						&mut *done,
					);
				}
				outcome::tech => {
					let era_now = player(cx.gs, p as u32).era;
					if era_now > 0 {
						again(cx.gs, &mut kind);
						continue;
					}
					let mut best = -1;
					let mut researching = -1;
					let mut best_score = i32::MAX;
					let count = cx.gs.scenario.tech_count;
					let mut t = 0;
					while t < cx.gs.scenario.tech_count {
						let tech = t;
						t += 1;
						if tech == -1 || tech == count {
							continue;
						}
						let known = cx.gs.game.per_tech_1.as_ref().expect("the game's techs")
							[tech as usize] as u32;
						if known & bit(id_of(cx.gs)) != 0 || tech >= count {
							continue;
						}
						let record = scenario::tech(cx.gs, tech);
						let (era, prerequisites) = (record.era, record.prerequisites);
						if era > player(cx.gs, p as u32).era || era == -1 {
							continue;
						}
						let mut ready = true;
						let mut k = 0;
						while k < 4 && ready {
							ready = Player::has_tech(cx.gs, p, prerequisites[k]);
							k += 1;
						}
						if !ready || era > most_tech_era {
							continue;
						}
						is_multiplayer(cx.gs);
						if player(cx.gs, p as u32).research == tech {
							researching = tech;
							continue;
						}
						if tech >= 0 && tech < count {
							let mut deepest = least_depth;
							for prerequisite in prerequisites {
								let d = Player::tech_chain_depth(cx.gs, p, prerequisite, 1);
								if d > deepest {
									deepest = d;
								}
							}
							if deepest > most_depth {
								continue;
							}
						}
						let chance = draw(cx.gs, tech_draw);
						let score = Player::tech_value(cx.gs, p, tech, false, false) + chance;
						if score < best_score {
							best = tech;
							best_score = score;
						}
					}
					if best == -1 {
						best = researching;
					}
					if best == -1 {
						again(cx.gs, &mut kind);
						continue;
					}
					sound(cx, p, sound_hut);
					let tribe = hut_tribe(cx.gs, p);
					let id = id_of(cx.gs);
					let name = scenario::tech(cx.gs, best).name.view().to_vec();
					cx.ui.hut_message(
						cx.gs,
						cx.es,
						id,
						at as i32,
						up as i32,
						tribe,
						outcome::tech,
						HutValue::text(&name),
						best,
					);
					if is_multiplayer(cx.gs) {
						cx.ui.unlock_technology(cx.gs, cx.es, id, best, 0, 1, 1);
					} else {
						Player::unlock_technology(cx, p, best, 0, 1, 1);
					}
					*done = 1;
				}
				outcome::barbarians => {
					let q = player(cx.gs, p as u32);
					let (cities, military) = (q.city_count, q.military_unit_count);
					if has_trait(cx.gs, p, trait_2)
						|| cx.gs.nearest_city_steps < barbarian_city_distance
						|| cities == 0
						|| military == 0
						|| u.is_some_and(|u| {
							Unit::has_ability(cx.gs, u, UnitType::all_terrain_as_roads as i32)
						}) {
						again(cx.gs, &mut kind);
						continue;
					}
					let tribe = hut_tribe(cx.gs, p);
					let (mut spawned, mut left, mut r#type) = (0, barbarian_units, 0);
					for k in 1..9 {
						let direction = (cx.gs.game.turn + k) % 8 + 1;
						neighbor_offset(direction, &mut dx, &mut dy);
						let map = &cx.gs.scenario.map;
						let nx = map.wrap_x(x + dx);
						let ny = map.wrap_y(y + dy);
						if !map.in_bounds(nx, ny) {
							continue;
						}
						if cx.gs.tiles[tile_at(cx.gs, nx, ny)].is_water() != 0 {
							continue;
						}
						if holder_at(cx.gs, nx, ny, -1, true) != -1 {
							continue;
						}
						if draw(cx.gs, left.max(1) as u32) == 0 {
							continue;
						}
						r#type = cx.gs.scenario.rules.basic_barbarian;
						let made = Player::spawn_unit(
							cx,
							0,
							r#type,
							nx,
							ny,
							tribe,
							none as i32,
							0,
							0,
							none as i32,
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
						again(cx.gs, &mut kind);
						continue;
					}
					sound(cx, p, sound_hut);
					let id = id_of(cx.gs);
					let name = type_name(cx.gs, r#type);
					message(
						cx,
						id,
						tribe,
						outcome::barbarians,
						HutValue::text(&name),
						&mut *done,
					);
				}
				_ => {}
			}
		}
	}

	/// A hut taken by `u` (none: a city's), off its tile, unless the
	/// player is the barbarians.
	pub fn take_goody_hut(cx: &mut Cx<'_>, player_: i32, x: i32, y: i32, u: Option<UnitRef>) {
		let p = player_;
		if player(cx.gs, p as u32).id == 0 {
			return;
		}
		let t = tile_at(cx.gs, x, y);
		Tile::clear_flags(cx, t, 0, hut_bit, -1, -1);
		if on_screen(cx, x, y) && screen_explored(cx, x, y) {
			cx.ui.redraw_explored_tile(cx.gs, cx.es, x, y);
		}
		let mut done = 0;
		let kind = if u.is_some() {
			Player::hut_kind(cx.gs, p)
		} else {
			outcome::city
		};
		Player::hut_outcome(cx, p, x, y, kind, &mut done, u);
		if player(cx.gs, p as u32).id == cx.ui.screen_player() {
			map_music_next_track(cx);
		}
	}

	/// A barbarian camp taken: its gold, the screen player told by the
	/// tribe's name, and the camp gone with its tribe free. A camp whose
	/// tribe is past the tribes, of an edited scenario's map, has no name
	/// and frees none.
	pub fn capture_camp(cx: &mut Cx<'_>, player_: i32, x: i32, y: i32) {
		let p = player_;
		let q = &mut cx.gs.players[p as u32 as usize];
		let gold = q.gold_key + q.gold_rest + camp_gold;
		q.set_treasury(gold);
		if cx.ui.screen_player() == player(cx.gs, p as u32).id {
			let tribe = cx.gs.tiles[tile_at(cx.gs, x, y)].get_barbarian_tribe() as i16;
			let name = scenario::civilization(cx.gs, 0)
				.city_names
				.as_ref()
				.and_then(|names| names.get(tribe as u16 as usize))
				.map(|name| name.text.view().to_vec())
				.unwrap_or_default();
			text_param(cx, 0, &name);
			cx.ui
				.map_message(cx.gs, cx.es, x, y, str_capture_barbarian.get(), 0);
			play_sound_effect(cx, sound_gold);
		}
		let t = tile_at(cx.gs, x, y);
		Tile::clear_flags(cx, t, 0, camp_bit, -1, -1);
		let tribe = cx.gs.tiles[tile_at(cx.gs, x, y)].get_barbarian_tribe() as i16;
		if let Some(in_use) = cx
			.gs
			.game
			.barbarian_tribes_in_use
			.get_mut(i32::from(tribe) as u32 as usize)
		{
			*in_use = 0;
		}
		let t = tile_at(cx.gs, x, y);
		cx.gs.tiles[t].set_barbarian_tribe(-1);
		if on_screen(cx, x, y) && screen_explored(cx, x, y) {
			cx.ui.redraw_map();
		}
	}

	/// A unit of a type at its capital, in a flag game; a point for a
	/// player without cities. A player outside the 32, the player of a race
	/// that none plays (Civilization::player's -1), is in no game.
	pub fn spawn_at_capital(cx: &mut Cx<'_>, player_: i32, r#type: i32) {
		let Some(p) = cx.gs.players.get(player_ as u32 as usize) else {
			return;
		};
		let (id, cities, capital) = (p.id, p.city_count, p.capital);
		let game = &cx.gs.game;
		if game.player_bits & bit(id) == 0 || game.flags & flag_games == 0 {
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
		Player::spawn_unit(
			cx,
			player_,
			r#type,
			cx_,
			cy_,
			none as i32,
			none as i32,
			0,
			0,
			none as i32,
		);
	}

	/// From a random type on (the game's draw of the count), each type in
	/// steps of 3 (or 1 where 3 divides the count): one not of ability 0 that
	/// the barbarians and the player's civilization have, of the tile's class
	/// (sea on water), of the player's era (a type without a tech of the
	/// first), and that every other player in the game has or can build. The
	/// count where none is.
	pub fn hut_unit_type(gs: &mut GameState, player_: i32, x: i32, y: i32) -> i32 {
		let p = player_;
		let map = &gs.scenario.map;
		let index = ((((map.width >> 1) as u32).wrapping_mul(y as u32)
			+ (((x as u32) & 0xFFFF) >> 1))
			& 0xFFFF) as i32;
		let cls = i32::from(gs.tiles[map.tile(gs, index)].is_water() != 0);
		let count = gs.scenario.unit_type_count;
		let step = if count % 3 != 0 { 3 } else { 1 };
		let mut t = gs.game.random.draw(count as u32) & 0xffff;
		let (race, era) = (player(gs, p as u32).race, player(gs, p as u32).era);
		for _ in 0..count {
			let r#type = scenario::unit_type(gs, t);
			let mut fits = !r#type.has_ability(0)
				&& r#type.available_to & 1 != 0
				&& r#type.available_to & (1u32 << (race as u32 & 31)) != 0
				&& r#type.unit_class == cls;
			if fits {
				let tech = r#type.required_tech;
				fits = era
					== if tech == -1 {
						0
					} else {
						scenario::tech(gs, tech).era
					};
			}
			if fits {
				let (mut players, mut have) = (0, 0);
				for k in 1..Player::count {
					let q = player(gs, k);
					if gs.game.player_bits & (1u32 << (q.id as u32 & 31)) == 0 {
						continue;
					}
					players += 1;
					let n = q
						.unit_type_counts
						.as_ref()
						.expect("a player's counts of unit types")[t as usize];
					if n > 0 {
						have += i32::from(n);
					} else if Player::can_build_unit(gs, k as i32, t, 1, false) {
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
	pub fn tech_chain_depth(gs: &mut GameState, player_: i32, tech: i32, depth: i32) -> i32 {
		if tech < 0 || tech >= gs.scenario.tech_count {
			return depth;
		}
		let mut deepest = -9999;
		let prerequisites = scenario::tech(gs, tech).prerequisites;
		for prerequisite in prerequisites {
			let d = Player::tech_chain_depth(gs, player_, prerequisite, depth + 1);
			if d > deepest {
				deepest = d;
			}
		}
		deepest
	}
}

impl Unit {
	/// Whether it can pillage (x, y), having not attacked or with blitz, of a
	/// tile without a city or colony that has an improvement to take.
	pub fn can_pillage(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> bool {
		if gs.units[unit].status & has_attacked != 0 && !type_or_army_has(gs, unit, UnitType::blitz)
		{
			return false;
		}
		let t = &gs.tiles[tile_at(gs, x, y)];
		if t.has_city() || t.has_colony() {
			return false;
		}
		// The buildings alone (airfield, radar tower, outpost) leave nothing to
		// pillage.
		t.get_overlays(0) & pillageable != 0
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
		let u = unit;
		let map_message =
			|cx: &mut Cx<'_>, key: &[u8]| cx.ui.map_message(cx.gs, cx.es, x, y, key, 1);
		let is_air = |gs: &GameState| scenario::unit_type(gs, gs.units[u].r#type).unit_class == air;
		if bombard && !Fighter::bombard_roll(cx.gs, Some(u), x, y) {
			Unit::bombard_animation(cx, u, x, y, false);
			let screen = cx.ui.screen_player();
			if cx.gs.units[u].owner != screen && player_ != screen {
				return;
			}
			let own = cx.gs.units[u].owner == screen;
			if is_air(cx.gs) {
				map_message(
					cx,
					if own {
						str_bomb_failed.get()
					} else {
						str_their_bomb_failed.get()
					},
				);
			} else {
				map_message(
					cx,
					if own {
						str_bombard_failed.get()
					} else {
						str_their_bombard_failed.get()
					},
				);
			}
			return;
		}
		let owner = cx.gs.units[u].owner;
		Player::count_aggression(cx.gs, owner, player_, aggression_pillage);
		let t: TileRef = tile_at(cx.gs, x, y);
		let overlays = |gs: &GameState| gs.tiles[t].get_overlays(0);
		if cx.gs.tiles[t].has_barricade(0) != 0 {
			// A barricade falls back to a fortress; the rest stays.
			let kept = overlays(cx.gs);
			Tile::clear_flags(cx, t, 0, pillaged, x, y);
			Tile::set_flags(cx, t, 0, (kept & !barricade_bit) | fortress_bit, x, y);
		} else if cx.gs.tiles[t].has_railroad(cx.gs, 0) != 0 {
			Tile::clear_flags(cx, t, 0, railroad_bit, x, y);
		} else if overlays(cx.gs) & land_improvements != 0 {
			Tile::clear_flags(cx, t, 0, land_improvements, x, y);
		} else {
			if cx.gs.tiles[t].has_airfield(0) != 0 {
				let id = cx.gs.tiles[t].get_building();
				if let Some(base) = cx.gs.airbase_list.object(i32::from(id)) {
					crate::tile::MapBuilding::remove_airbase(cx, base, true);
				}
			}
			if cx.gs.tiles[t].has_outpost(0) != 0 {
				Map::remove_outpost(cx, x, y);
			}
			if cx.gs.tiles[t].has_radar(0) != 0 {
				Map::remove_radar_tower(cx, x, y);
			}
			Tile::clear_flags(cx, t, 0, pillaged, x, y);
		}
		let owner_id = player(cx.gs, owner as u32).id;
		if cx.gs.tiles[tile_at(cx.gs, x, y)].explored & bit(owner_id) != 0 {
			Player::reveal_tile(cx, owner, x, y);
		}
		Unit::bombard_animation(cx, u, x, y, true);
		let screen = cx.ui.screen_player();
		if (owner == screen || player_ == screen) && bombard {
			let own = owner == screen;
			if is_air(cx.gs) {
				map_message(
					cx,
					if own {
						str_bomb_succeeded.get()
					} else {
						str_their_bomb_succeeded.get()
					},
				);
			} else {
				map_message(
					cx,
					if own {
						str_bombard_succeeded.get()
					} else {
						str_their_bombard_succeeded.get()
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
				none as i32,
				none as i32,
				none as i32,
				screen,
				None,
			);
			if let Some(near) = near {
				let noun = Player::civ_noun(cx, owner);
				text_param(cx, 0, &noun);
				let name = cx.gs.cities[near].name.view().to_vec();
				text_param(cx, 1, &name);
				let adjective = Player::civ_adjective(cx.gs, owner);
				text_param(cx, 2, &adjective);
				map_message(
					cx,
					if bombard {
						str_have_arty_destroyed.get()
					} else {
						str_have_destroyed.get()
					},
				);
			}
		}
		if on_screen(cx, x, y) && screen_explored(cx, x, y) {
			cx.ui.redraw_map();
		}
		if bombard
			&& scenario::unit_type(cx.gs, cx.gs.units[u].r#type).creates_craters != 0
			&& overlays(cx.gs) & pillaged == 0
		{
			let with_craters = overlays(cx.gs) | craters_bit;
			Tile::set_flags(cx, t, 0, with_craters, x, y);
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
		let u = unit;
		let t = tile_at(cx.gs, x, y);
		if cx.gs.tiles[t].has_city() || cx.gs.tiles[t].has_colony() {
			return;
		}
		let territory = i32::from(cx.gs.tiles[t].get_territory());
		let owner = cx.gs.units[u].owner;
		if territory > 0 {
			if !is_multiplayer(cx.gs) && !Unit::confirm_war(cx, u, territory, true) {
				return;
			}
			if is_multiplayer(cx.gs)
				&& cx.gs.game.human_players & bit(player(cx.gs, owner as u32).id) != 0
			{
				Player::declare_war(cx, owner, territory, 0);
			}
			Unit::may_declare_war(cx, u, territory, true);
		} else {
			// Outside anyone's territory, each player near the tile counts it.
			for p in 1..Player::count as i32 {
				if cx.gs.game.player_bits & bit(player(cx.gs, p as u32).id) == 0 || p == owner {
					continue;
				}
				if Map::territory_near(cx.gs, x, y, p) {
					cx.gs.players[p as usize].relations[owner as u32 as usize]
						[Player::incidents as usize] += 1;
				}
			}
		}
		let kind = scenario::unit_type(cx.gs, cx.gs.units[u].r#type).unit_class;
		if kind == air && Unit::try_flying_over_tile(cx, u, x, y) {
			return;
		}
		if kind == air {
			if cx.ui.watches(cx.gs, x, y, u) {
				Unit::animate_strike(cx, u, x, y);
			}
		} else {
			let screen = cx.ui.screen_player();
			if is_multiplayer(cx.gs) {
				cx.gs.game.debug_bits &= !0x0c;
			}
			let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
			let seen = cx.gs.game.debug_bits & 8 != 0
				|| Player::sees_tile(cx.gs, screen, ux, uy)
				|| player(cx.gs, screen as u32).contact[owner as u32 as usize]
					& Player::military_map
					!= 0;
			if seen
				&& Game::preferences_for(cx.gs, kind) & watch_captures != 0
				&& !is_multiplayer(cx.gs)
			{
				cx.ui.show_tile(cx.gs, cx.es, x, y);
				cx.gs.units[u].unknown_1dc = 1;
				let facing = direction(cx.gs, x - ux, y - uy) as u32;
				Unit::play_attack_animation(cx, u, facing as i32);
				cx.gs.units[u].unknown_1dc = 0;
			}
		}
		// It spends all its moves on a barricade and a road move's elsewhere;
		// an army spends them only on a barricade.
		let barricade = |gs: &GameState| gs.tiles[t].has_barricade(0) != 0;
		if !type_has(cx.gs, cx.gs.units[u].r#type, UnitType::army) || barricade(cx.gs) {
			cx.gs.units[u].status |= has_attacked;
			if barricade(cx.gs) {
				cx.gs.units[u].moves_used = Unit::max_move_points(cx.gs, u);
			} else {
				cx.gs.units[u].moves_used += cx.gs.scenario.rules.road_movement_rate;
			}
		}
		if cx.gs.tiles[t].get_overlays(0) & pillaged == 0 {
			Unit::bombard_animation(cx, u, x, y, false);
			return;
		}
		if !is_multiplayer(cx.gs) {
			Unit::destroy_tile_improvements(cx, u, bombard, x, y, territory);
			return;
		}
		if is_multiplayer_host(cx.gs) {
			let id = cx.gs.units[u].id;
			cx.ui
				.send_pillage(cx.gs, cx.es, id, u8::from(bombard), x, y, territory);
		}
	}

	/// The units of `player` on (x, y) its battle's win captures or destroys;
	/// whether none were. The walk's next slot is a local.
	pub fn capture_units(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32, player_: i32) -> u8 {
		let u = unit;
		let mut next = 0;
		// The player of a race, the whole of eax but in a flag's return,
		// which takes its low byte.
		let race_player = |gs: &GameState, race: i32| scenario::civilization(gs, race).player(gs);
		let captive_player = |gs: &GameState, v: UnitRef| {
			let race = i32::from(gs.units[v].captive_race);
			if race == -1 {
				-1
			} else {
				i32::from(race_player(gs, race) as i8)
			}
		};
		let flag =
			|gs: &GameState, v: UnitRef| Unit::has_ability(gs, v, UnitType::flag_unit as i32);
		let spawn = |cx: &mut Cx<'_>, owner: i32, r#type: i32, race: i32| {
			Player::spawn_unit(
				cx,
				owner,
				r#type,
				x,
				y,
				none as i32,
				none as i32,
				1,
				0,
				race,
			)
		};
		// 0x005b70b3 pushes the race's full player result. The other two
		// paths push the attacker's owner dword (0x005b7154, 0x005b7818).
		let replay = |gs: &mut GameState, who: i32| {
			let (ux, uy) = (gs.units[u].x, gs.units[u].y);
			Replay::add(gs, replay_flag, who, ux, uy, None, 0);
		};
		let at_capital = |cx: &mut Cx<'_>, who: i32, r#type: i32| {
			Player::spawn_at_capital(cx, who, r#type);
		};
		// The battle's animation of a unit of a kind, where the screen player
		// watches: the network game's queue, or played here with the unit
		// facing the attacker.
		let animate = |cx: &mut Cx<'_>, v: UnitRef, kind: u32| {
			if is_multiplayer(cx.gs) {
				let id = cx.gs.units[v].id;
				let now = civ3_core::timer::milliseconds();
				mp::queue_animation(cx.gs, id, kind as i32, -1, now, !0, !0, !0, 0);
				return;
			}
			let (vx, vy) = (cx.gs.units[v].x, cx.gs.units[v].y);
			cx.ui.show_tile(cx.gs, cx.es, vx, vy);
			cx.ui.set_animating(true);
			cx.gs.units[v].unknown_1dc = 1;
			let facing = direction(cx.gs, cx.gs.units[u].x - vx, cx.gs.units[u].y - vy);
			cx.gs.units[v].animation.direction = facing;
			cx.ui.play_unit(cx.gs, cx.es, v, kind as i32, false);
			cx.gs.units[v].unknown_1dc = 0;
			cx.ui.set_animating(false);
		};
		let watched = |cx: &Cx<'_>, v: UnitRef, art: bool| {
			let (vx, vy) = (cx.gs.units[v].x, cx.gs.units[v].y);
			let class = scenario::unit_type(cx.gs, cx.gs.units[u].r#type).unit_class;
			screen_sees(cx, vx, vy)
				&& Game::preferences_for(cx.gs, class) & watch_captures != 0
				&& (!art || {
					let info = cx.gs.units[v]
						.animation
						.info
						.expect("a unit's animation has its art");
					cx.es.unit_type_arts[info].has(kind_captured) as u8 != 0
				})
		};
		let mut nothing_captured = 1u8;
		let mut dying: Option<UnitRef> = None;
		// The flags of a flag game the units of `player` carry go home.
		if cx.gs.game.flags & flag_games != 0 {
			walk_each(cx, &mut next, x, y, &mut |cx, id| {
				let Some(v) = find_unit(cx.gs, id) else {
					return;
				};
				if cx.gs.units[v].owner != player_ || cx.gs.units[v].captive_race == -1 {
					return;
				}
				if cx.gs.tiles[tile_at(cx.gs, x, y)].is_water() != 0 {
					let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
					// 0x005b6e33 sign-extends the captive player's byte before the
					// push.
					let who = captive_player(cx.gs, v);
					Replay::add(cx.gs, replay_flag, who, ux, uy, None, 0);
					let r#type = cx.gs.units[v].captive_type;
					let who = captive_player(cx.gs, v);
					at_capital(cx, who, i32::from(r#type));
				} else {
					let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
					let captive_type = i32::from(cx.gs.units[v].captive_type);
					let made = Player::spawn_unit(
						cx,
						player_,
						captive_type,
						ux,
						uy,
						none as i32,
						none as i32,
						1,
						0,
						none as i32,
					);
					if let Some(made) = made {
						cx.gs.units[made].race = i32::from(cx.gs.units[v].captive_race);
					}
				}
				cx.gs.units[v].captive_race = -1;
				cx.gs.units[v].captive_type = -1;
			});
		}
		let mut several_captured = false;
		let mut several_destroyed = false;
		let mut captured = -1;
		let mut destroyed = -1;
		walk_each(cx, &mut next, x, y, &mut |cx, id| {
			let Some(v) = find_unit(cx.gs, id) else {
				return;
			};
			let u_owner = cx.gs.units[u].owner;
			if cx.gs.units[v].owner != player_ || u_owner == player_ {
				return;
			}
			if Unit::defence_strength(cx.gs, v) != 0
				&& scenario::unit_type(cx.gs, cx.gs.units[v].r#type).unit_class != air
			{
				return;
			}
			let mut count_captured = |r#type: i32| {
				if captured == -1 {
					captured = r#type;
				} else {
					several_captured = true;
				}
			};
			// A capture into units of the attacker's: of the unit's type, or the
			// RULE section's captured unit for each of its population cost.
			let (v_type, v_race, v_owner) = (
				cx.gs.units[v].r#type,
				cx.gs.units[v].race,
				cx.gs.units[v].owner,
			);
			let mut capture = |cx: &mut Cx<'_>, art: bool, count_captured: &mut dyn FnMut(i32)| {
				nothing_captured = 0;
				count_captured(v_type);
				if watched(cx, v, art) {
					animate(cx, v, kind_captured);
				}
				spawn(cx, u_owner, v_type, v_race);
			};
			'outcome: {
				if u_owner == 0 {
					break 'outcome;
				}
				let game_flags = cx.gs.game.flags;
				let water = cx.gs.tiles[tile_at(cx.gs, x, y)].is_water() != 0;
				if water && scenario::unit_type(cx.gs, v_type).unit_class != UnitType::sea {
					if game_flags & flag_games == 0 || !flag(cx.gs, v) {
						break 'outcome;
					}
					let who = race_player(cx.gs, v_race);
					replay(cx.gs, who);
					let who = race_player(cx.gs, v_race);
					at_capital(cx, who, v_type);
					break 'outcome;
				}
				if game_flags & capture_the_flag != 0 && flag(cx.gs, v) {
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
				if game_flags & return_the_flag != 0 && flag(cx.gs, v) {
					if cx.gs.scenario.game_setup.capture_any_flag == 0 {
						let gs = &*cx.gs;
						let setup = &gs.scenario.game_setup;
						let alliance = |p: i32| setup.civ_alliance(player(gs, p as u32).race);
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
				if Unit::defence_strength(cx.gs, v) != 0 {
					break 'outcome;
				}
				let population_cost = scenario::unit_type(cx.gs, v_type).population_cost;
				if population_cost > 0 {
					nothing_captured = 0;
					if watched(cx, v, false) {
						animate(cx, v, kind_captured);
					}
					let mut k = 0;
					while k < scenario::unit_type(cx.gs, v_type).population_cost {
						count_captured(v_type);
						let captured_unit = cx.gs.scenario.rules.captured_unit;
						spawn(cx, u_owner, captured_unit, v_race);
						k += 1;
					}
					break 'outcome;
				}
				if !Player::can_build_unit(cx.gs, u_owner, v_type, 1, false) {
					break 'outcome;
				}
				if type_or_army_has(cx.gs, v, UnitType::nuclear)
					|| type_has(cx.gs, v_type, UnitType::army)
					|| Unit::has_ability(cx.gs, v, UnitType::great_leader as i32)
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
				&& game_flags & flag_games != 0
				&& flag(cx.gs, v)
				&& cx.gs.scenario.game_setup.respawn_flag_units == 1
			{
				let who = race_player(cx.gs, v_race);
				at_capital(cx, who, v_type);
			}
			if destroyed == -1 {
				if game_flags & flag_games == 0 || !flag(cx.gs, v) {
					destroyed = v_type;
				}
			} else {
				several_destroyed = true;
			}
			let (vx, vy) = (cx.gs.units[v].x, cx.gs.units[v].y);
			let class = scenario::unit_type(cx.gs, cx.gs.units[u].r#type).unit_class;
			let shown = screen_sees(cx, vx, vy)
				&& captured == -1
				&& !type_or_army_has(cx.gs, v, UnitType::nuclear)
				&& !type_or_army_has(cx.gs, v, UnitType::tactical_missile)
				&& Game::preferences_for(cx.gs, class) & watch_captures != 0;
			if is_multiplayer(cx.gs) {
				if let Some(dying) = dying {
					let id = cx.gs.units[dying].id;
					let now = civ3_core::timer::milliseconds();
					mp::queue_animation(cx.gs, id, kind_death as i32, u_owner, now, !0, !0, !0, 0);
				}
				dying = Some(v);
			} else if shown {
				cx.ui.show_tile(cx.gs, cx.es, vx, vy);
				cx.ui.set_animating(true);
				cx.gs.units[v].unknown_1dc = 1;
				let facing = direction(cx.gs, cx.gs.units[u].x - vx, cx.gs.units[u].y - vy);
				cx.gs.units[v].animation.direction = facing;
				cx.ui.play_unit(cx.gs, cx.es, v, kind_death as i32, false);
				cx.gs.units[v].unknown_1dc = 0;
				cx.ui.set_animating(false);
			}
			Player::count_aggression(cx.gs, u_owner, v_owner, 1);
			if !is_multiplayer(cx.gs) {
				Unit::despawn(cx, v, u_owner, false, false, false, false, false, false);
			}
		});
		let u_owner = cx.gs.units[u].owner;
		if is_multiplayer(cx.gs) {
			if let Some(dying) = dying {
				let now = civ3_core::timer::milliseconds();
				let (ux, uy, u_id) = (cx.gs.units[u].x, cx.gs.units[u].y, cx.gs.units[u].id);
				let facing =
					direction(cx.gs, cx.gs.units[dying].x - ux, cx.gs.units[dying].y - uy) as u32;
				let id = cx.gs.units[dying].id;
				mp::queue_animation(
					cx.gs,
					id,
					kind_death as i32,
					u_owner,
					now,
					2,
					u_id as u32,
					facing,
					0,
				);
				nothing_captured = 0;
			} else if is_multiplayer_host(cx.gs) {
				if let Some(city) = city_at(cx.gs, x, y)
					&& let Some(listed) = cx.gs.city_list.object(cx.gs.cities[city].id)
				{
					// The flags hold the 512 cities a game may have.
					let id = cx.gs.cities[listed].id;
					if let Some(f) = cx.gs.mp_object.city_flags.get_mut(id as u32 as usize) {
						*f = 0;
					}
				}
				let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
				let facing = direction(cx.gs, x - ux, y - uy) as u32;
				cx.ui.send_capture(cx.gs, cx.es, u, facing as i32);
				nothing_captured = 0;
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
			if captured != -1 {
				if several_captured {
					let hidden = !screen_sees(cx, x, y);
					message(cx, str_units_captured.get(), hidden);
				} else {
					name_param(cx, captured);
					let hidden = !screen_sees(cx, x, y);
					message(cx, str_unit_captured.get(), hidden);
				}
			} else if destroyed != -1 {
				if several_destroyed {
					let hidden = !screen_sees(cx, x, y);
					message(cx, str_units_destroyed.get(), hidden);
				} else {
					name_param(cx, destroyed);
					let hidden = !screen_sees(cx, x, y);
					message(cx, str_unit_destroyed.get(), hidden);
				}
			}
		} else if u_owner == screen && captured != -1 {
			if several_captured {
				message(cx, str_their_units_captured.get(), false);
			} else {
				name_param(cx, captured);
				message(cx, str_their_unit_captured.get(), false);
			}
		}
		nothing_captured
	}
}

/// The walk of the units on (x, y), each id as the walk reaches it: the
/// next slot is the caller's local, which each call of `each` may move on
/// through its own changes to the tile's units.
fn walk_each(
	cx: &mut Cx<'_>,
	next: &mut i32,
	x: i32,
	y: i32,
	each: &mut dyn FnMut(&mut Cx<'_>, i32),
) {
	if !cx.gs.scenario.map.in_bounds(x, y) {
		return;
	}
	let tile = tile_at(cx.gs, x, y);
	let mut id = Stack { next: &mut *next }.first(cx.gs, tile);
	while id != -1 {
		each(cx, id);
		id = Stack { next: &mut *next }.after(cx.gs);
	}
}

#[cfg(test)]
mod tests {
	use std::fmt::Write;

	use civ3_engine::state::EngineState;

	use super::*;
	use crate::biq::civilization::Civilization;
	use crate::biq::tech::Tech;

	/// Expected sequences of 24 consecutive hut outcomes per difficulty, trait,
	/// and no-cities flag combination.
	const expected_kinds: &str = include_str!("tests/hut_kinds.txt");

	#[test]
	fn hut_kinds_as_the_cpp() {
		let mut es = Box::new(EngineState::new());
		let mut gs = GameState::new(&mut es);
		gs.scenario.civilizations = Some(vec![Civilization::default(), Civilization::default()]);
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
						write!(out, " {}", Player::hut_kind(&mut gs, 1)).unwrap();
					}
					writeln!(out, " {}", gs.game.random.state).unwrap();
				}
			}
		}
		assert_eq!(out, expected_kinds);
	}

	/// Checks prerequisite chain depths on a small tech tree, including an
	/// out-of-range tech index.
	#[test]
	fn tech_chains_as_the_cpp() {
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
				depths.push(Player::tech_chain_depth(&mut gs, 1, t, d));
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
