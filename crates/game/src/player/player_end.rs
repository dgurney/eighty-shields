//! A player's end: whether a player that lost a city or a unit is out of the
//! game, and if so its end: its contacts, cities, buildings and units gone,
//! an AI's new start where the game's rules give one, its deals ended, the
//! game's end for the person playing or the message of it for the others.
//!
//! neighbor_offset's offsets stay where the original's frame has them, as
//! locals.

use civ3_base::x86::{bit, checked_div};

use crate::biq::unit_type::UnitPrototype;
use crate::city::City;
use crate::game::Game;
use crate::map::map::neighbor_offset;
use crate::map::occupancy::{holder_at, occupier_at};
use crate::net::multiplayer::is_multiplayer;
use crate::path_manager::PathManager;
use crate::player::Leader;
use crate::player::player_economy::split_treasury;
use crate::source_literals::FLOAT_MINUS_1;
use crate::state::{Cx, GameState, find_city, find_unit, map, scenario};
use crate::tile::{MapBuilding, MapBuildingRef};
use crate::trash_array::TrashArray;
use crate::unit::Unit;

const NONE: u32 = 0xFFFF_FFFF;
// The game's flags of regicide and mass regicide (a king keeps a player in
// the game, and is placed with a new start), of the latter alone (seven
// kings), of the AI's new start, and of the flag games (a flag unit with
// one).
const REGICIDE_GAMES: u32 = 0x1800;
const MASS_REGICIDE: u32 = 0x1000;
const RESPAWN_GAMES: u32 = 0x80;
const FLAG_GAMES: u32 = 0x24000;
// The kings of mass regicide and of regicide.
const MASS_KINGS: i32 = 7;
const ONE_KING: i32 = 1;
// The worker actions' bit of founding a city (Settlers).
const FOUNDS_CITIES: u32 = 1 << 1;
// The AI strategy of a flag unit [guess].
const FLAG_STRATEGY: u32 = 1 << 18;
// A player's flag of a new start already had.
const RESPAWNED: u32 = 2;
// The tiles around a new start that no one else may hold or own.
const START_TILES: i32 = 0x79;
// A treasury's start: ten times the RULE's.
const START_GOLD_TIMES: i32 = 10;
// The kinds of deals that a player's end cancels between the others,
// against it [guess: a military alliance and a trade embargo].
const PACT_ALLIANCE: i32 = 1;
const PACT_EMBARGO: i32 = 2;
// The game's end's kind of a player destroyed [guess], and the network's
// players (mp_player's records).
const END_DESTROYED: i32 = 1;
const MP_PLAYERS: u32 = 8;

fn id_of(gs: &GameState, player: i32) -> i32 {
	gs.players[player as usize].id
}

/// The buildings of a list of the player's removed: whether any was.
fn remove_buildings(
	cx: &mut Cx<'_>,
	list: fn(&GameState) -> &TrashArray<MapBuildingRef>,
	owner: i32,
	mut remove: impl FnMut(&mut Cx<'_>, MapBuildingRef),
) -> bool {
	let mut any = false;
	let mut i = 0;
	while i <= list(cx.gs).last {
		let b = list(cx.gs).object(i);
		i += 1;
		let Some(b) = b else {
			continue;
		};
		if i32::from(cx.gs.map_buildings[b].owner()) != owner {
			continue;
		}
		remove(cx, b);
		any = true;
	}
	any
}

impl Leader {
	/// Its end, checked once it lost a city or a unit on `landmass` to
	/// `killer`: none for the barbarians; unless `forced`, a player of a city
	/// or of a unit that founds cities stays, in regicide one of a king. Else
	/// its contacts, cities, buildings and units go, an AI starts anew on the
	/// landmass once where the game's flags say so, its deals end, and the
	/// game ends for the person playing, won by the killer, or for the
	/// barbarians by the best score; another's end is a message. Whether it
	/// is out of the game.
	pub fn check_elimination(
		cx: &mut Cx<'_>,
		player: i32,
		landmass: i32,
		killer: i32,
		forced: bool,
	) -> bool {
		let player_index = player as usize;
		let (mut dx, mut dy) = (0, 0);
		let id = id_of(cx.gs, player);
		if id == 0 {
			return false;
		}
		if cx.gs.game.active_players & bit(id) != 0 {
			// Not forced, a player of a city, or a unit that founds cities,
			// stays; in regicide, one of a king, whatever its cities.
			if !forced {
				let flags = cx.gs.game.flags;
				if flags & REGICIDE_GAMES == 0 && cx.gs.players[player_index].city_count > 0 {
					return false;
				}
				let gs = &*cx.gs;
				let stays = (0..=gs.unit_list.last)
					.filter_map(|i| find_unit(gs, i))
					.filter(|&u| gs.units[u].owner == id)
					.any(|u| {
						if flags & REGICIDE_GAMES != 0 {
							Unit::has_ability(gs, u, UnitPrototype::KING as i32)
						} else {
							scenario::unit_type(gs, gs.units[u].r#type).actions
								[UnitPrototype::WORKER_ACTIONS as usize]
								& FOUNDS_CITIES
								!= 0
						}
					});
				if stays {
					return false;
				}
			}

			// Its contacts both ways, and its bits in the game's.
			for k in 1..Leader::COUNT as usize {
				if k as i32 == id || cx.gs.game.active_players & bit(cx.gs.players[k].id) == 0 {
					continue;
				}
				cx.gs.players[player_index].embassy[k] = 0;
				cx.gs.players[k].embassy[id as usize] = 0;
				cx.gs.players[player_index].spy[k] = 0;
				cx.gs.players[k].spy[id as usize] = 0;
			}
			let was_human = cx.gs.game.human_players & bit(id) != 0;
			let race = cx.gs.players[player_index].race;
			let game = &mut cx.gs.game;
			game.human_players &= !bit(id);
			game.active_players &= !bit(id);
			cx.gs.set_civ_in_play(race, false);

			// Its cities razed, its colonies, airbases, radar towers and
			// outposts removed, and its units despawned but those of one
			// ability, and those without hit points that another does not
			// take.
			let mut i = 0;
			while i <= cx.gs.city_list.last {
				if let Some(city) = find_city(cx.gs, i)
					&& i32::from(cx.gs.cities[city].owner) == id
					&& cx.gs.cities[city].population.size != 0
				{
					City::raze(cx, city, killer, true);
				}
				i += 1;
			}
			let mut removed = remove_buildings(
				cx,
				|gs| &gs.colony_list,
				id,
				|cx, b| MapBuilding::remove_colony(cx, b, false),
			);
			removed |= remove_buildings(
				cx,
				|gs| &gs.airbase_list,
				id,
				|cx, b| MapBuilding::remove_airbase(cx, b, false),
			);
			remove_buildings(
				cx,
				|gs| &gs.radar_tower_list,
				id,
				MapBuilding::remove_radar_tower,
			);
			remove_buildings(cx, |gs| &gs.outpost_list, id, MapBuilding::remove_outpost);
			let mut i = 0;
			while i <= cx.gs.unit_list.last {
				let unit_ref = find_unit(cx.gs, i);
				i += 1;
				let Some(unit_ref) = unit_ref else {
					continue;
				};
				if cx.gs.units[unit_ref].owner != id {
					continue;
				}
				if Unit::has_ability(cx.gs, unit_ref, UnitPrototype::FLAG_UNIT as i32) {
					continue;
				}
				if !Unit::has_ability(cx.gs, unit_ref, UnitPrototype::ARMY as i32)
					&& Unit::max_hit_points(cx.gs, unit_ref) - cx.gs.units[unit_ref].damage <= 0
				{
					continue;
				}
				Unit::kill(
					cx, unit_ref, killer, false, false, true, false, false, false,
				);
			}
			if removed {
				PathManager::recompute_all_trade(cx, false);
			}

			// An AI's new start, once: a city at the best place of its
			// landmass that no one holds, with no one's territory or units
			// around, and its units and gold.
			if !was_human
				&& landmass != -1
				&& cx.gs.players[player_index].flags & RESPAWNED == 0
				&& cx.gs.game.flags & RESPAWN_GAMES != 0
			{
				let (mut best, mut best_x, mut best_y) = (0, -1, -1);
				for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
					let map = &cx.gs.scenario.map;
					let half = map.width >> 1;
					let row = checked_div(i & 0xffff, half, "Leader::check_elimination");
					let x = (row & 1) + ((i & 0xffff) - row * half) * 2;
					let t = map.tile_at(cx.gs, x, row);
					if i32::from(cx.gs.tiles[t].continent()) != landmass {
						continue;
					}
					let (sx, sy) = (x & 0xffff, row & 0xffff);
					if holder_at(cx.gs, sx, sy, -1, true) != -1 {
						continue;
					}
					let gs = &*cx.gs;
					let free = (0..START_TILES).all(|k| {
						(dx, dy) = neighbor_offset(k);
						let map = &gs.scenario.map;
						let ax = map.wrap_x(sx + dx);
						let ay = map.wrap_y(sy + dy);
						if !map.in_bounds(ax, ay) {
							return true;
						}
						if gs.tiles[map::tile_at(gs, ax, ay)].territory() != 0 {
							return false;
						}
						let holder = occupier_at(gs, ax, ay, -1, true);
						holder <= 0 || holder == id
					});
					if !free {
						continue;
					}
					let score = Game::ai_site_value(cx.gs, sx, sy, id, false, None);
					if score > best {
						best = score;
						best_x = sx;
						best_y = sy;
					}
				}
				if cx.gs.scenario.map.in_bounds(best_x, best_y)
					&& let Some(city) =
						Leader::create_city(cx, player, best_x, best_y, -1, -1, &[], true)
				{
					let spawn = |cx: &mut Cx<'_>, r#type: i32| {
						Leader::spawn_unit(
							cx,
							player,
							r#type,
							best_x,
							best_y,
							NONE as i32,
							NONE as i32,
							0,
							0,
							NONE as i32,
						);
					};
					for _ in 0..3 {
						let defender = City::ai_best_defensive_land_unit(cx.gs, city, false, true);
						spawn(cx, defender);
					}
					let attacker = City::ai_best_offensive_land_unit(cx.gs, city);
					spawn(cx, attacker);
					let first = cx.gs.scenario.rules.start_unit_1;
					spawn(cx, first);
					let second = cx.gs.scenario.rules.start_unit_2;
					spawn(cx, second);
					let flags = cx.gs.game.flags;
					if flags & REGICIDE_GAMES != 0
						&& cx.gs.scenario.game_setup.auto_place_kings != 0
					{
						let kings = if flags & MASS_REGICIDE != 0 {
							MASS_KINGS
						} else {
							ONE_KING
						};
						for _ in 0..kings {
							let race = cx.gs.players[player_index].race;
							let king = scenario::civilization(cx.gs, race).king_unit;
							spawn(cx, king);
						}
					}
					if flags & FLAG_GAMES != 0
						&& cx.gs.scenario.game_setup.place_captured_units != 0
					{
						let gs = &*cx.gs;
						let race = gs.players[player_index].race;
						let has_flag = (0..=gs.unit_list.last)
							.filter_map(|i| find_unit(gs, i))
							.any(|u| {
								let unit = &gs.units[u];
								// The captor's player, as the byte the original keeps.
								let captor = if unit.princess_race == -1 {
									-1
								} else {
									scenario::civilization(gs, i32::from(unit.princess_race))
										.player(gs) as i8
								};
								i32::from(captor) == id
									|| (unit.race == race
										&& scenario::unit_type(gs, unit.r#type).ai_strategies
											& FLAG_STRATEGY
											!= 0)
							});
						if !has_flag {
							let flag = cx.gs.scenario.rules.flag_unit;
							spawn(cx, flag);
						}
					}
					let start = cx.gs.scenario.rules.starting_treasury * START_GOLD_TIMES;
					let leader = &mut cx.gs.players[player_index];
					let total = leader.gold_rest + start + leader.gold_key;
					(leader.gold_key, leader.gold_rest) = split_treasury(total);
					leader.flags |= RESPAWNED;
					let race = leader.race;
					cx.gs.game.active_players |= bit(id);
					cx.gs.set_civ_in_play(race, true);
					return false;
				}
			}

			// Its deals with the others, and theirs against it.
			for j in 1..Leader::COUNT as i32 {
				let q_id = cx.gs.players[j as usize].id;
				if j == id || cx.gs.game.active_players & bit(q_id) == 0 {
					continue;
				}
				Leader::end_all_deals(cx, player, j, false);
				for k in 1..Leader::COUNT as i32 {
					if k == id
						|| k == j
						|| cx.gs.game.active_players & bit(cx.gs.players[k as usize].id) == 0
					{
						continue;
					}
					Leader::end_deal_giving_to(cx, j, k, PACT_ALLIANCE, id, false);
					Leader::end_deal_giving_to(cx, j, k, PACT_EMBARGO, id, false);
				}
			}
			// The others at war with it and mobilized are no longer.
			for k in 1..Leader::COUNT as usize {
				let other = &cx.gs.players[k];
				if k as i32 == id
					|| cx.gs.game.active_players & bit(other.id) == 0
					|| other.at_war[id as usize] == 0
					|| other.mobilized != 1
				{
					continue;
				}
				cx.gs.players[k].mobilized = 0;
				let mut i = 0;
				while i <= cx.gs.city_list.last {
					if let Some(city) = find_city(cx.gs, i)
						&& i32::from(cx.gs.cities[city].owner) == cx.gs.players[k].id
					{
						City::city_yield(cx.gs, city);
					}
					i += 1;
				}
			}

			// The person's end is the game's, won by the killer, or by the
			// barbarians by the best score of the others; another's is a
			// message.
			cx.gs.players[player_index].destroyed_by = killer as i8;
			if id == cx.ui.screen_player() {
				let winner = if killer == 0 {
					let mut winner = -1;
					let mut best = f64::from(FLOAT_MINUS_1);
					for at in (1..Leader::COUNT as i32).rev() {
						if at == id || at > cx.gs.game.last_player {
							continue;
						}
						let s = f64::from(cx.gs.players[at as usize].score.get());
						if s > best {
							best = s;
							winner = at;
						}
					}
					winner
				} else {
					killer
				};
				if cx.gs.game.is_offline_mp == 0 {
					let was = cx.gs.game.end_kind;
					cx.gs.game.end_kind = END_DESTROYED;
					cx.gs.game.winner = winner;
					cx.gs.back_to_menu = 1;
					cx.gs.quit_game = 1;
					if was == -1 {
						if is_multiplayer(cx.gs) {
							cx.ui.close(cx.gs, cx.es);
						}
						crate::victory_end::end_sequence(cx, END_DESTROYED, winner);
					}
				}
			} else {
				cx.ui.civ_destroyed(cx.gs, cx.es, id, killer);
			}
		}

		// A network game's players of its, dropped.
		if is_multiplayer(cx.gs) {
			for k in 1..=MP_PLAYERS {
				if cx.ui.mp_player_record(k).player == id_of(cx.gs, player) {
					cx.ui.drop_player(cx.gs, cx.es, k as i32);
				}
			}
		}
		true
	}
}
