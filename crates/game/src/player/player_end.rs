//! A player's end: whether a player that lost a city or a unit is out of the
//! game, and if so its end: its contacts, cities, buildings and units gone,
//! an AI's new start where the game's rules give one, its deals ended, the
//! game's end for the person playing or the message of it for the others.
//!
//! neighbor_offset's offsets stay where the original's frame has them, as
//! locals.

use civ3_base::x86::{bit, checked_div};

use crate::biq::unit_type::UnitType;
use crate::city::City;
use crate::game::{Game, clamp_int};
use crate::id_list::IdList;
use crate::map::map::neighbor_offset;
use crate::map::occupancy::{holder_at, occupier_at};
use crate::net::multiplayer::is_multiplayer;
use crate::player::Player;
use crate::player::player_economy::split_treasury;
use crate::source_literals::float_minus_1;
use crate::state::{Cx, GameState, find_city, find_unit, map, scenario};
use crate::tile::{MapBuilding, MapBuildingRef};
use crate::trade_net::TradeNet;
use crate::unit::Unit;

const none: u32 = 0xFFFF_FFFF;
// The game's flags of regicide and mass regicide (a king keeps a player in
// the game, and is placed with a new start), of the latter alone (seven
// kings), of the AI's new start, and of the flag games (a flag unit with
// one).
const regicide_games: u32 = 0x1800;
const mass_regicide: u32 = 0x1000;
const respawn_games: u32 = 0x80;
const flag_games: u32 = 0x24000;
// The kings of mass regicide and of regicide.
const mass_kings: i32 = 7;
const one_king: i32 = 1;
// The worker actions' bit of founding a city (Settlers).
const founds_cities: u32 = 1 << 1;
// The AI strategy of a flag unit [guess].
const flag_strategy: u32 = 1 << 18;
// A player's flag of a new start already had.
const respawned: u32 = 2;
// The tiles around a new start that no one else may hold or own, and the
// hit points that units' are clamped to.
const start_tiles: i32 = 0x79;
const most_hit_points: i32 = 9999;
// A treasury's start: ten times the RULE's.
const start_gold_times: i32 = 10;
// The kinds of deals that a player's end cancels between the others,
// against it [guess: a military alliance and a trade embargo].
const pact_alliance: i32 = 1;
const pact_embargo: i32 = 2;
// The game's end's kind of a player destroyed [guess], and the network's
// players (mp_player's records).
const end_destroyed: i32 = 1;
const mp_players: u32 = 8;

fn id_of(gs: &GameState, player: i32) -> i32 {
	gs.players[player as usize].id
}

/// The buildings of a list of the player's removed: whether any was.
fn remove_buildings(
	cx: &mut Cx<'_>,
	list: fn(&GameState) -> &IdList<MapBuildingRef>,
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

impl Player {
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
		let pl = player as usize;
		let (mut dx, mut dy) = (0, 0);
		let id = id_of(cx.gs, player);
		if id == 0 {
			return false;
		}
		if cx.gs.game.player_bits & bit(id) != 0 {
			// Not forced, a player of a city, or a unit that founds cities,
			// stays; in regicide, one of a king, whatever its cities.
			if !forced {
				let flags = cx.gs.game.flags;
				if flags & regicide_games == 0 && cx.gs.players[pl].city_count > 0 {
					return false;
				}
				let gs = &*cx.gs;
				let mut i = 0;
				while i <= gs.unit_list.last {
					if let Some(u) = find_unit(gs, i)
						&& gs.units[u].owner == id
					{
						if flags & regicide_games != 0 {
							if Unit::has_ability(gs, u, UnitType::king as i32) {
								return false;
							}
						} else if scenario::unit_type(gs, gs.units[u].r#type).actions
							[UnitType::worker_actions as usize]
							& founds_cities
							!= 0
						{
							return false;
						}
					}
					i += 1;
				}
			}

			// Its contacts both ways, and its bits in the game's.
			for k in 1..Player::count as usize {
				if k as i32 == id || cx.gs.game.player_bits & bit(cx.gs.players[k].id) == 0 {
					continue;
				}
				cx.gs.players[pl].embassy[k] = 0;
				cx.gs.players[k].embassy[id as usize] = 0;
				cx.gs.players[pl].spy[k] = 0;
				cx.gs.players[k].spy[id as usize] = 0;
			}
			let was_human = cx.gs.game.human_players & bit(id) != 0;
			let race = cx.gs.players[pl].race;
			let game = &mut cx.gs.game;
			game.human_players &= !bit(id);
			game.player_bits &= !bit(id);
			game.races &= !bit(race);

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
			removed = remove_buildings(
				cx,
				|gs| &gs.airbase_list,
				id,
				|cx, b| MapBuilding::remove_airbase(cx, b, false),
			) || removed;
			remove_buildings(
				cx,
				|gs| &gs.radar_tower_list,
				id,
				|cx, b| MapBuilding::remove_radar_tower(cx, b),
			);
			remove_buildings(
				cx,
				|gs| &gs.outpost_list,
				id,
				|cx, b| MapBuilding::remove_outpost(cx, b),
			);
			let mut i = 0;
			while i <= cx.gs.unit_list.last {
				let u = find_unit(cx.gs, i);
				i += 1;
				let Some(u) = u else {
					continue;
				};
				if cx.gs.units[u].owner != id {
					continue;
				}
				if Unit::has_ability(cx.gs, u, UnitType::flag_unit as i32) {
					continue;
				}
				if !Unit::has_ability(cx.gs, u, UnitType::army as i32) {
					let most = Unit::max_hit_points(cx.gs, u);
					let left = most - cx.gs.units[u].damage;
					if clamp_int(left, 0, most_hit_points) as u32 == 0 {
						continue;
					}
				}
				Unit::despawn(cx, u, killer, false, false, true, false, false, false);
			}
			if removed {
				TradeNet::recompute_resources(cx, false);
			}

			// An AI's new start, once: a city at the best place of its
			// landmass that no one holds, with no one's territory or units
			// around, and its units and gold.
			if !was_human
				&& landmass != -1
				&& cx.gs.players[pl].flags & respawned == 0
				&& cx.gs.game.flags & respawn_games != 0
			{
				let (mut best, mut best_x, mut best_y) = (0, -1, -1);
				let mut i = 0;
				while i < i32::from(cx.gs.scenario.map.tile_count) {
					let map = &cx.gs.scenario.map;
					let half = map.width >> 1;
					let row = checked_div(i & 0xffff, half, "Player::check_elimination");
					let x = (row & 1) + ((i & 0xffff) - row * half) * 2;
					i += 1;
					let t = map.tile_at(cx.gs, x, row);
					if i32::from(cx.gs.tiles[t].get_landmass()) != landmass {
						continue;
					}
					let (sx, sy) = (x & 0xffff, row & 0xffff);
					if holder_at(cx.gs, sx, sy, -1, true) != -1 {
						continue;
					}
					let mut free = true;
					let mut k = 0;
					while k < start_tiles && free {
						neighbor_offset(k, &mut dx, &mut dy);
						k += 1;
						let map = &cx.gs.scenario.map;
						let ax = map.wrap_x(sx + dx);
						let ay = map.wrap_y(sy + dy);
						if !map.in_bounds(ax, ay) {
							continue;
						}
						if u32::from(cx.gs.tiles[map::tile_at(cx.gs, ax, ay)].get_territory())
							& 0xff
							!= 0
						{
							free = false;
							continue;
						}
						let holder = occupier_at(cx.gs, ax, ay, -1, true);
						if holder > 0 && holder != id {
							free = false;
						}
					}
					if !free {
						continue;
					}
					let score = Game::city_site_value(cx.gs, sx, sy, id, false, None) as u32 as i32;
					if score > best {
						best = score;
						best_x = sx;
						best_y = sy;
					}
				}
				if cx.gs.scenario.map.in_bounds(best_x, best_y)
					&& let Some(city) =
						Player::create_city(cx, player, best_x, best_y, -1, -1, &[], true)
				{
					let spawn = |cx: &mut Cx<'_>, r#type: u32| {
						Player::spawn_unit(
							cx,
							player,
							r#type as i32,
							best_x,
							best_y,
							none as i32,
							none as i32,
							0,
							0,
							none as i32,
						);
					};
					for _ in 0..3 {
						let defender = City::best_defender(cx.gs, city, 0, 1);
						spawn(cx, defender as u32);
					}
					let attacker = City::best_attacker(cx.gs, city);
					spawn(cx, attacker as u32);
					let first = cx.gs.scenario.rules.start_unit_1;
					spawn(cx, first as u32);
					let second = cx.gs.scenario.rules.start_unit_2;
					spawn(cx, second as u32);
					let flags = cx.gs.game.flags;
					if flags & regicide_games != 0
						&& cx.gs.scenario.game_setup.auto_place_kings != 0
					{
						let kings = if flags & mass_regicide != 0 {
							mass_kings
						} else {
							one_king
						};
						for _ in 0..kings {
							let race = cx.gs.players[pl].race;
							let king = scenario::civilization(cx.gs, race).king_unit;
							spawn(cx, king as u32);
						}
					}
					if flags & flag_games != 0
						&& cx.gs.scenario.game_setup.place_captured_units != 0
					{
						let gs = &*cx.gs;
						let race = gs.players[pl].race;
						let mut has_flag = false;
						let mut i = 0;
						while i <= gs.unit_list.last && !has_flag {
							let u = find_unit(gs, i);
							i += 1;
							let Some(u) = u else {
								continue;
							};
							let unit = &gs.units[u];
							let mut captor: i8 = -1;
							if unit.captive_race != -1 {
								captor = scenario::civilization(gs, i32::from(unit.captive_race))
									.player(gs) as u32
									as i8;
							}
							if i32::from(captor) == id {
								has_flag = true;
							} else if unit.race == race
								&& scenario::unit_type(gs, unit.r#type).ai_strategies
									& flag_strategy
									!= 0
							{
								has_flag = true;
							}
						}
						if !has_flag {
							let flag = cx.gs.scenario.rules.flag_unit;
							spawn(cx, flag as u32);
						}
					}
					let start = cx.gs.scenario.rules.starting_treasury * start_gold_times;
					let p = &mut cx.gs.players[pl];
					let total = p.gold_rest + start + p.gold_key;
					split_treasury(&mut p.gold_key, &mut p.gold_rest, total);
					p.flags |= respawned;
					let race = p.race;
					cx.gs.game.player_bits |= bit(id);
					cx.gs.game.races |= bit(race);
					return false;
				}
			}

			// Its deals with the others, and theirs against it.
			for j in 1..Player::count as i32 {
				let q_id = cx.gs.players[j as usize].id;
				if j == id || cx.gs.game.player_bits & bit(q_id) == 0 {
					continue;
				}
				Player::cancel_deals(cx, player, j, false);
				for k in 1..Player::count as i32 {
					if k == id
						|| k == j
						|| cx.gs.game.player_bits & bit(cx.gs.players[k as usize].id) == 0
					{
						continue;
					}
					Player::cancel_pact(cx, j, k, pact_alliance, id, false);
					Player::cancel_pact(cx, j, k, pact_embargo, id, false);
				}
			}
			// The others at war with it and mobilized are no longer.
			for k in 1..Player::count as usize {
				if k as i32 == id {
					continue;
				}
				let other = cx.gs.players[k].id;
				if cx.gs.game.player_bits & bit(other) == 0 {
					continue;
				}
				if cx.gs.players[k].at_war[id as usize] == 0 {
					continue;
				}
				if cx.gs.players[k].mobilized != 1 {
					continue;
				}
				cx.gs.players[k].mobilized = 0;
				let mut i = 0;
				while i <= cx.gs.city_list.last {
					if let Some(city) = find_city(cx.gs, i)
						&& i32::from(cx.gs.cities[city].owner) == cx.gs.players[k].id
					{
						City::recompute_yields_and_happiness(cx.gs, city);
					}
					i += 1;
				}
			}

			// The person's end is the game's, won by the killer, or by the
			// barbarians by the best score of the others; another's is a
			// message.
			cx.gs.players[pl].destroyed_by = killer as i8;
			if id == cx.ui.screen_player() {
				let mut winner = killer;
				if killer == 0 {
					winner = -1;
					let mut best = f64::from(*float_minus_1.get());
					let mut k = Player::count as i32 - 1;
					while k >= 1 {
						let at = k;
						k -= 1;
						if at == id || at > cx.gs.game.last_player {
							continue;
						}
						let s = f64::from(cx.gs.players[at as usize].score.get());
						if !(s > best) {
							continue;
						}
						best = s;
						winner = at;
					}
				}
				if cx.gs.game.is_offline_mp == 0 {
					let was = cx.gs.game.end_kind;
					cx.gs.game.end_kind = end_destroyed;
					cx.gs.game.winner = winner;
					cx.gs.back_to_menu = 1;
					cx.gs.quit_game = 1;
					if was == -1 {
						if is_multiplayer(cx.gs) {
							cx.ui.close(cx.gs, cx.es);
						}
						crate::victory_end::end(cx, end_destroyed, winner);
					}
				}
			} else {
				cx.ui.civ_destroyed(cx.gs, cx.es, id, killer);
			}
		}

		// A network game's players of its, dropped.
		if is_multiplayer(cx.gs) {
			for k in 0..mp_players {
				if cx.ui.mp_player_record(k + 1).player == id_of(cx.gs, player) {
					cx.ui.drop_player(cx.gs, cx.es, (k + 1) as i32);
				}
			}
		}
		true
	}
}
