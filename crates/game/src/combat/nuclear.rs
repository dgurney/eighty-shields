//! Nuclear strikes, their diplomatic consequences and SDI.

use civ3_engine::graphics::snippets::text_param_string;

use crate::biq::unit_type::UnitType;
use crate::city::City;
use crate::interface::{Popup, PopupKind};
use crate::map::Map;
use crate::map::map::{city_at, neighbor_offset};
use crate::map::occupancy::holder_at;
use crate::net::multiplayer::{is_multiplayer, is_multiplayer_host};
use crate::player::Player;
use crate::state::map::tile_at;
use crate::state::{Cx, GameState, player, player_mut, scenario};
use crate::tile::MapBuilding;
use crate::unit::{Unit, UnitRef, find_unit};

mod source_literals {
	civ3_base::string!(pub str_our_nuke_failed = b"OURNUKEFAILED");
	civ3_base::string!(pub str_their_nuke_failed_by_others = b"THEIRNUKEFAILEDBYOTHERS");
	civ3_base::string!(pub str_their_nuke_failed_by_us = b"THEIRNUKEFAILEDBYUS");
}

use source_literals::*;

/// The victim's and the witnesses' counters of a nuclear strike
/// (unit_nuke, 0x005b3d10), toward the attacker.
const nuked_by: usize = 11;
const witnessed_nuke_by: usize = 12;

fn player_id(gs: &GameState, p: i32) -> u32 {
	player(gs, p as u32).id as u32
}
fn alive(gs: &GameState, p: i32) -> bool {
	gs.game.player_bits & 1 << (player_id(gs, p) & 31) != 0
}
fn human(gs: &GameState, p: i32) -> bool {
	gs.game.human_players & 1 << (player_id(gs, p) & 31) != 0
}
fn ours_to_send(cx: &Cx<'_>, u: UnitRef) -> bool {
	let owner = cx.gs.units[u].owner;
	owner == cx.ui.screen_player()
		|| (is_multiplayer_host(cx.gs) as u8 != 0 && !human(cx.gs, owner))
}
fn allied(gs: &GameState, p: i32, q: i32) -> bool {
	player(gs, p as u32).treaties[q as usize] & 4 != 0
}
fn at_war(gs: &GameState, p: i32, q: i32) -> bool {
	player(gs, p as u32).is_at_war_with(q as u32)
}
fn declare(cx: &mut Cx<'_>, p: i32, q: i32, reason: u32) {
	Player::declare_war(cx, p, q, reason as i32);
}
fn detach(cx: &mut Cx<'_>, u: UnitRef) {
	if cx.gs.units[u].container != -1 {
		Unit::disembark(cx, u, -1, -1);
	}
}
fn remove_unit(cx: &mut Cx<'_>, u: UnitRef) {
	if is_multiplayer(cx.gs) {
		let id = cx.gs.units[u].id;
		cx.ui.despawn(cx.gs, cx.es, id, 0, 0, 0, 0, 0);
	} else {
		Unit::despawn(cx, u, 0, false, false, false, false, false, false);
	}
}
fn watches(cx: &Cx<'_>, u: UnitRef, x: i32, y: i32) -> bool {
	cx.ui.watches(cx.gs, x, y, u)
}
fn draw(gs: &mut GameState, n: u32) -> i32 {
	gs.game.random.draw(n)
}
fn hit_points(gs: &GameState, u: UnitRef) -> i32 {
	(Unit::max_hit_points(gs, u) - gs.units[u].damage).clamp(0, 9999)
}

/// The tiles of the blast around (x, y), the centre first, that are on the
/// map, in neighbor_offset's order.
fn blast_area(gs: &GameState, x: i32, y: i32) -> Vec<(i32, i32)> {
	let mut dy_storage = 0;
	let mut dx_storage = 0;
	let map = &gs.scenario.map;
	let mut tiles = Vec::with_capacity(9);
	for n in 0..9 {
		neighbor_offset(n, &mut dx_storage, &mut dy_storage);
		let nx = map.wrap_x(x + dx_storage);
		let ny = map.wrap_y(y + dy_storage);
		if map.in_bounds(nx, ny) {
			tiles.push((nx, ny));
		}
	}
	tiles
}

/// The barbarians' tribe of a camp no longer in use. A tribe outside the
/// game's marks is left, where the original writes past them.
fn release_tribe(gs: &mut GameState, tribe: i16) {
	if let Some(mark) = gs
		.game
		.barbarian_tribes_in_use
		.get_mut(tribe as i32 as u32 as usize)
	{
		*mark = 0;
	}
}

impl Unit {
	pub fn prepare_nuke(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) -> bool {
		let u = unit;
		cx.gs.nuke_victims = [0; 32];
		let owner = cx.gs.units[u].owner;
		for (nx, ny) in blast_area(cx.gs, x, y) {
			let t = tile_at(cx.gs, nx, ny);
			let territory = u32::from(cx.gs.tiles[t].get_territory());
			if territory != 0 && territory != owner as u32 {
				cx.gs.nuke_victims[territory as i32 as usize] = 1;
			}
			let holder = holder_at(cx.gs, nx, ny, owner, false);
			if holder > 0 && holder != owner {
				cx.gs.nuke_victims[holder as usize] = 1;
			}
		}
		for p in 1..32 {
			if alive(cx.gs, p)
				&& cx.gs.nuke_victims[p as usize] != 0
				&& !is_multiplayer(cx.gs)
				&& !Unit::confirm_war(cx, u, p, true)
			{
				return false;
			}
		}
		true
	}

	pub fn nuke(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		let u = unit;
		if !Unit::prepare_nuke(cx, u, x, y) {
			return;
		}
		let roll = draw(cx.gs, 4);
		if is_multiplayer(cx.gs) {
			cx.gs.units[u].status |= 4;
		}
		let mut sdi = -1;
		for p in 1..32 {
			if !alive(cx.gs, p) || cx.gs.nuke_victims[p as usize] == 0 {
				continue;
			}
			let owner = cx.gs.units[u].owner;
			if is_multiplayer(cx.gs) && !allied(cx.gs, p, owner) {
				declare(cx, owner, p, 0);
			}
			Unit::may_declare_war(cx, u, p, true);
			if Player::count_wonders_with_small_flag(cx.gs, p, 0x40, None) > 0 {
				sdi = p;
				// The first SDI owner ends this loop, including the war
				// handling.
				break;
			}
		}
		for p in 1..32 {
			if !alive(cx.gs, p) {
				continue;
			}
			let owner = cx.gs.units[u].owner;
			if cx.gs.nuke_victims[p as usize] != 0 {
				player_mut(cx.gs, p as u32).relations[owner as usize][nuked_by] += 1;
				continue;
			}
			for q in 1..32 {
				if !alive(cx.gs, q) || cx.gs.nuke_victims[q as usize] == 0 || at_war(cx.gs, p, q) {
					continue;
				}
				let owner = cx.gs.units[u].owner;
				player_mut(cx.gs, p as u32).relations[owner as usize][witnessed_nuke_by] += 1;
				if !human(cx.gs, p)
					&& player(cx.gs, p as u32).contact[owner as usize] & Player::has_contact != 0
					&& Player::roll_to_declare_war(cx.gs, p, owner) != 0
					&& !allied(cx.gs, p, owner)
				{
					declare(cx, p, owner, 1);
				}
				break;
			}
		}
		Unit::animate_nuke_launch(cx, u);
		let intercepted = sdi != -1 && roll != 0;
		if !is_multiplayer(cx.gs) {
			let mut victims = cx.gs.nuke_victims;
			if intercepted {
				Unit::nuke_intercepted(cx, u, x, y, sdi, &mut victims);
			} else {
				Unit::nuke_blast(cx, u, x, y, &mut victims);
			}
			return;
		}
		detach(cx, u);
		if watches(cx, u, x, y) {
			if intercepted {
				Unit::animate_sdi(cx, u, x, y);
			} else {
				Unit::animate_nuke_blast(cx, u, x, y);
			}
		}
		if ours_to_send(cx, u) {
			// The 32 victims' bytes as the 8 dwords the message copies.
			let victims: Vec<i32> = cx
				.gs
				.nuke_victims
				.chunks_exact(4)
				.map(|word| i32::from_le_bytes([word[0], word[1], word[2], word[3]]))
				.collect();
			let id = cx.gs.units[u].id;
			cx.ui.send_nuke(cx.gs, cx.es, id, x, y, sdi, &victims, roll);
		}
	}

	pub fn nuke_intercepted(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		x: i32,
		y: i32,
		sdi: i32,
		victims: &mut [u8],
	) {
		let u = unit;
		let mut popup = Popup::new(cx, PopupKind::shared);
		if !is_multiplayer(cx.gs) {
			detach(cx, u);
			if watches(cx, u, x, y) {
				Unit::animate_sdi(cx, u, x, y);
			}
			remove_unit(cx, u);
		} else {
			let id = cx.gs.units[u].id;
			cx.ui.despawn(cx.gs, cx.es, id, 0, 0, 0, 0, 0);
		}
		let key;
		let screen = cx.ui.screen_player();
		if cx.gs.units[u].owner == screen {
			key = str_our_nuke_failed.get();
		} else {
			if victims[screen as usize] == 0 {
				popup.release(cx);
				return;
			}
			let defended = Player::count_wonders_with_small_flag(cx.gs, screen, 0x40, None) > 0;
			let owner = cx.gs.units[u].owner;
			let attacker = Player::civ_adjective(cx.gs, owner);
			text_param_string(cx.es, 0, &attacker, -1, -1);
			if !defended {
				let protector = Player::civ_adjective(cx.gs, sdi);
				text_param_string(cx.es, 1, &protector, -1, -1);
			}
			key = if defended {
				str_their_nuke_failed_by_us.get()
			} else {
				str_their_nuke_failed_by_others.get()
			};
		}
		let flags = if is_multiplayer(cx.gs) { 0x4000 } else { 0 };
		popup.text(cx, key, -1, None, flags);
		popup.show(cx);
		popup.release(cx);
	}

	pub fn nuke_blast(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32, victims: &mut [u8]) {
		let u = unit;
		if !is_multiplayer(cx.gs) {
			detach(cx, u);
			if watches(cx, u, x, y) {
				Unit::animate_nuke_blast(cx, u, x, y);
			}
			remove_unit(cx, u);
		} else if ours_to_send(cx, u) {
			remove_unit(cx, u);
		}
		cx.gs.game.nuclear_events += 1;
		if let Some(city) = city_at(cx.gs, x, y) {
			let mut b = 0;
			while b < cx.gs.scenario.building_count {
				if City::has_unprotected_improvement(cx.gs, city, b) && draw(cx.gs, 2) == 0 {
					City::add_or_remove_improvement(cx, city, b, 0, 0);
				}
				b += 1;
			}
		}
		for (nx, ny) in blast_area(cx.gs, x, y) {
			if let Some(city) = city_at(cx.gs, nx, ny)
				&& cx.gs.cities[city].population.size > 1
			{
				let size = cx.gs.cities[city].population.size;
				let count = if nx == x && ny == y { size / 2 } else { 1 };
				City::remove_population(cx, city, count, -1, false);
			}
			let t = tile_at(cx.gs, nx, ny);
			if cx.gs.tiles[t].has_colony() {
				let building = i32::from(cx.gs.tiles[t].get_building());
				if let Some(colony) = cx.gs.colony_list.object(building) {
					MapBuilding::remove_colony(cx, colony, true);
				}
			}
			if cx.gs.tiles[t].has_airfield(0) != 0 {
				let mut id = 0;
				while id <= cx.gs.unit_list.last {
					if let Some(aircraft) = find_unit(&cx.gs.unit_list, id)
						&& cx.gs.units[aircraft].x == nx
						&& cx.gs.units[aircraft].y == ny
						&& scenario::unit_type(cx.gs, cx.gs.units[aircraft].r#type).unit_class
							== UnitType::air
					{
						remove_unit(cx, aircraft);
					}
					id += 1;
				}
				let building = i32::from(cx.gs.tiles[t].get_building());
				if let Some(base) = cx.gs.airbase_list.object(building) {
					MapBuilding::remove_airbase(cx, base, true);
				}
			}
			if cx.gs.tiles[t].has_radar(0) != 0 {
				Map::remove_radar_tower(cx, nx, ny);
			}
			if cx.gs.tiles[t].has_outpost(0) != 0 {
				Map::remove_outpost(cx, nx, ny);
			}
			if cx.gs.tiles[t].has_camp(0) != 0 {
				crate::map::Tile::clear_flags(cx, t, 0, 0x80, -1, -1);
				let tribe = cx.gs.tiles[t].get_barbarian_tribe() as i16;
				release_tribe(cx.gs, tribe);
				cx.gs.tiles[t].set_barbarian_tribe(-1);
			}
			if !cx.gs.tiles[t].has_city() {
				crate::map::Tile::clear_flags(cx, t, 0, 3, nx, ny);
			}
			crate::map::Tile::clear_flags(cx, t, 0, 0x3c, -1, -1);
			if !cx.gs.tiles[t].has_city() && cx.gs.tiles[t].is_water() == 0 {
				crate::map::Tile::set_flags(cx, t, 0, 0x40, nx, ny);
			}
			let mut id = 0;
			while id <= cx.gs.unit_list.last {
				if let Some(target) = find_unit(&cx.gs.unit_list, id)
					&& cx.gs.units[target].x == nx
					&& cx.gs.units[target].y == ny
					&& !Unit::has_ability(cx.gs, target, 0x10)
				{
					let container = find_unit(&cx.gs.unit_list, cx.gs.units[target].container);
					if !container.is_some_and(|c| Unit::has_ability(cx.gs, c, 0x12)) {
						let kind =
							scenario::unit_type(cx.gs, cx.gs.units[target].r#type).unit_class;
						if Unit::defence_strength(cx.gs, target) > 0
							&& !((kind == UnitType::land || kind == UnitType::sea)
								&& hit_points(cx.gs, target) < 2)
							&& draw(cx.gs, 3) == 0
						{
							let state = cx.gs.units[target].state;
							if state != Unit::fortified && state != 0xf {
								Unit::set_state(cx, target, 0);
							}
							let left = (hit_points(cx.gs, target) / 2).max(1);
							cx.gs.units[target].damage =
								(Unit::max_hit_points(cx.gs, target) - left).max(0);
						} else {
							remove_unit(cx, target);
						}
					}
				}
				id += 1;
			}
			let terrain = cx.gs.tiles[t].terrain_rule_74(cx.gs);
			if terrain != -1 && terrain < 4 {
				Map::change_tile_terrain(cx, terrain, nx, ny);
			}
			let owner = cx.gs.units[u].owner;
			Player::reveal_tile(cx, owner, nx, ny);
		}
		for p in 1..32 {
			if alive(cx.gs, p) && victims[p as usize] != 0 {
				let owner = cx.gs.units[u].owner;
				Player::count_aggression(cx.gs, owner, p, 8);
			}
		}
		let screen = cx.ui.screen_player();
		if cx.ui.tile_on_screen(cx.gs, x, y, 0, 0)
			&& cx.gs.tiles[tile_at(cx.gs, x, y)].explored & 1 << (player_id(cx.gs, screen) & 31)
				!= 0
		{
			cx.ui.redraw_map();
		}
	}
}
