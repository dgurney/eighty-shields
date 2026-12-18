//! Nuclear strikes, their diplomatic consequences and SDI.

use civ3_engine::graphics::snippets::text_param_string;

use crate::biq::unit_type::UnitPrototype;
use crate::city::City;
use crate::interface::{Popup, PopupKind};
use crate::map::Civ3World;
use crate::map::map::{city_at, neighbor_offset};
use crate::map::occupancy::holder_at;
use crate::net::multiplayer::{is_multiplayer, is_multiplayer_host};
use crate::player::Leader;
use crate::state::map::tile_at;
use crate::state::{Cx, GameState, player, player_mut, scenario};
use crate::tile::MapBuilding;
use crate::unit::{Unit, UnitRef, find_unit};

mod source_literals {
	pub const STR_OUR_NUKE_FAILED: &[u8] = b"OURNUKEFAILED";
	pub const STR_THEIR_NUKE_FAILED_BY_OTHERS: &[u8] = b"THEIRNUKEFAILEDBYOTHERS";
	pub const STR_THEIR_NUKE_FAILED_BY_US: &[u8] = b"THEIRNUKEFAILEDBYUS";
}

use source_literals::*;

fn player_id(gs: &GameState, player_slot: i32) -> u32 {
	player(gs, player_slot as u32).id as u32
}
fn alive(gs: &GameState, player: i32) -> bool {
	gs.game.active_players & 1 << (player_id(gs, player) & 31) != 0
}
fn human(gs: &GameState, player: i32) -> bool {
	gs.game.human_players & 1 << (player_id(gs, player) & 31) != 0
}
fn ours_to_send(cx: &Cx<'_>, unit: UnitRef) -> bool {
	let owner = cx.gs.units[unit].owner;
	owner == cx.ui.screen_player() || (is_multiplayer_host(cx.gs) && !human(cx.gs, owner))
}
fn allied(gs: &GameState, player_slot: i32, other: i32) -> bool {
	player(gs, player_slot as u32).treaties[other as usize] & Leader::TREATY_LOCKED_ALLIANCE != 0
}
fn at_war(gs: &GameState, player_slot: i32, other: i32) -> bool {
	player(gs, player_slot as u32).is_at_war_with(other as u32)
}
fn declare(cx: &mut Cx<'_>, player: i32, other: i32, reason: u32) {
	Leader::declare_war(cx, player, other, reason as i32);
}
fn detach(cx: &mut Cx<'_>, unit: UnitRef) {
	if cx.gs.units[unit].container != -1 {
		Unit::exit_transport(cx, unit, -1, -1);
	}
}
fn remove_unit(cx: &mut Cx<'_>, unit: UnitRef) {
	if is_multiplayer(cx.gs) {
		let id = cx.gs.units[unit].id;
		cx.ui.send_kill_unit(cx.gs, cx.es, id, 0, 0, 0, 0, 0);
	} else {
		Unit::kill(cx, unit, 0, false, false, false, false, false, false);
	}
}
fn watches(cx: &Cx<'_>, unit: UnitRef, x: i32, y: i32) -> bool {
	cx.ui.watches(cx.gs, x, y, unit)
}
fn draw(gs: &mut GameState, n: u32) -> i32 {
	gs.game.random.draw(n)
}
fn hit_points(gs: &GameState, unit: UnitRef) -> i32 {
	(Unit::max_hit_points(gs, unit) - gs.units[unit].damage).clamp(0, 9999)
}

/// The tiles of the blast around (x, y), the centre first, that are on the
/// map, in neighbor_offset's order.
fn blast_area(gs: &GameState, x: i32, y: i32) -> Vec<(i32, i32)> {
	let map = &gs.scenario.map;
	let mut tiles = Vec::with_capacity(9);
	for n in 0..9 {
		let (dx_storage, dy_storage) = neighbor_offset(n);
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
		.get_mut(i32::from(tribe) as u32 as usize)
	{
		*mark = 0;
	}
}

impl Unit {
	pub fn prepare_nuke(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) -> bool {
		cx.gs.nuke_victims = [0; 32];
		let owner = cx.gs.units[unit].owner;
		for (nx, ny) in blast_area(cx.gs, x, y) {
			let t = tile_at(cx.gs, nx, ny);
			let territory = u32::from(cx.gs.tiles[t].territory());
			if territory != 0 && territory != owner as u32 {
				cx.gs.nuke_victims[territory as i32 as usize] = 1;
			}
			let holder = holder_at(cx.gs, nx, ny, owner, false);
			if holder > 0 && holder != owner {
				cx.gs.nuke_victims[holder as usize] = 1;
			}
		}
		for player in 1..32 {
			if alive(cx.gs, player)
				&& cx.gs.nuke_victims[player as usize] != 0
				&& !is_multiplayer(cx.gs)
				&& !Unit::act_of_aggression(cx, unit, player, true)
			{
				return false;
			}
		}
		true
	}

	pub fn nuke(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		if !Unit::prepare_nuke(cx, unit, x, y) {
			return;
		}
		let roll = draw(cx.gs, 4);
		if is_multiplayer(cx.gs) {
			cx.gs.units[unit].status |= 4;
		}
		let mut sdi = -1;
		for player_slot in 1..32 {
			if !alive(cx.gs, player_slot) || cx.gs.nuke_victims[player_slot as usize] == 0 {
				continue;
			}
			let owner = cx.gs.units[unit].owner;
			if is_multiplayer(cx.gs) && !allied(cx.gs, player_slot, owner) {
				declare(cx, owner, player_slot, 0);
			}
			Unit::do_act_of_aggression(cx, unit, player_slot, true);
			if Leader::count_wonders_with_small_flag(cx.gs, player_slot, 0x40, None) > 0 {
				sdi = player_slot;
				// The first SDI owner ends this loop, including the war
				// handling.
				break;
			}
		}
		for player_slot in 1..32 {
			if !alive(cx.gs, player_slot) {
				continue;
			}
			let owner = cx.gs.units[unit].owner;
			if cx.gs.nuke_victims[player_slot as usize] != 0 {
				player_mut(cx.gs, player_slot as u32).relations[owner as usize]
					[Leader::NUCLEAR_STRIKES_SUFFERED as usize] += 1;
				continue;
			}
			for other in 1..32 {
				if !alive(cx.gs, other)
					|| cx.gs.nuke_victims[other as usize] == 0
					|| at_war(cx.gs, player_slot, other)
				{
					continue;
				}
				let owner = cx.gs.units[unit].owner;
				player_mut(cx.gs, player_slot as u32).relations[owner as usize]
					[Leader::NUCLEAR_STRIKES_WITNESSED as usize] += 1;
				if !human(cx.gs, player_slot)
					&& player(cx.gs, player_slot as u32).contact[owner as usize]
						& Leader::HAS_CONTACT
						!= 0
					&& Leader::ai_is_pissed_off_at(cx.gs, player_slot, owner)
					&& !allied(cx.gs, player_slot, owner)
				{
					declare(cx, player_slot, owner, 1);
				}
				break;
			}
		}
		Unit::animate_nuke_launch(cx, unit);
		let intercepted = sdi != -1 && roll != 0;
		if !is_multiplayer(cx.gs) {
			let mut victims = cx.gs.nuke_victims;
			if intercepted {
				Unit::nuke_intercepted(cx, unit, x, y, sdi, &mut victims);
			} else {
				Unit::nuke_blast(cx, unit, x, y, &mut victims);
			}
			return;
		}
		detach(cx, unit);
		if watches(cx, unit, x, y) {
			if intercepted {
				Unit::animate_sdi(cx, unit, x, y);
			} else {
				Unit::draw_nuke(cx, unit, x, y);
			}
		}
		if ours_to_send(cx, unit) {
			// The 32 victims' bytes as the 8 dwords the message copies.
			let victims: Vec<i32> = cx
				.gs
				.nuke_victims
				.chunks_exact(4)
				.map(|word| i32::from_le_bytes([word[0], word[1], word[2], word[3]]))
				.collect();
			let id = cx.gs.units[unit].id;
			cx.ui
				.send_nuke_detonate(cx.gs, cx.es, id, x, y, sdi, &victims, roll);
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
		let mut popup = Popup::new(cx, PopupKind::Shared);
		if !is_multiplayer(cx.gs) {
			detach(cx, unit);
			if watches(cx, unit, x, y) {
				Unit::animate_sdi(cx, unit, x, y);
			}
			remove_unit(cx, unit);
		} else {
			let id = cx.gs.units[unit].id;
			cx.ui.send_kill_unit(cx.gs, cx.es, id, 0, 0, 0, 0, 0);
		}
		let screen = cx.ui.screen_player();
		let key = if cx.gs.units[unit].owner == screen {
			STR_OUR_NUKE_FAILED
		} else {
			if victims[screen as usize] == 0 {
				popup.release(cx);
				return;
			}
			let defended = Leader::count_wonders_with_small_flag(cx.gs, screen, 0x40, None) > 0;
			let owner = cx.gs.units[unit].owner;
			let attacker = Leader::civ_adjective(cx.gs, owner);
			text_param_string(cx.es, 0, &attacker, -1, -1);
			if !defended {
				let protector = Leader::civ_adjective(cx.gs, sdi);
				text_param_string(cx.es, 1, &protector, -1, -1);
			}
			if defended {
				STR_THEIR_NUKE_FAILED_BY_US
			} else {
				STR_THEIR_NUKE_FAILED_BY_OTHERS
			}
		};
		let flags = if is_multiplayer(cx.gs) { 0x4000 } else { 0 };
		popup.text(cx, key, -1, None, flags);
		popup.show(cx);
		popup.release(cx);
	}

	pub fn nuke_blast(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32, victims: &mut [u8]) {
		if !is_multiplayer(cx.gs) {
			detach(cx, unit);
			if watches(cx, unit, x, y) {
				Unit::draw_nuke(cx, unit, x, y);
			}
			remove_unit(cx, unit);
		} else if ours_to_send(cx, unit) {
			remove_unit(cx, unit);
		}
		cx.gs.game.nuclear_events += 1;
		if let Some(city) = city_at(cx.gs, x, y) {
			for building_id in 0..cx.gs.scenario.building_count {
				if City::has_unprotected_improvement(cx.gs, city, building_id)
					&& draw(cx.gs, 2) == 0
				{
					City::add_or_remove_improvement(cx, city, building_id, 0, 0);
				}
			}
		}
		for (nx, ny) in blast_area(cx.gs, x, y) {
			if let Some(city) = city_at(cx.gs, nx, ny)
				&& cx.gs.cities[city].population.size > 1
			{
				let size = cx.gs.cities[city].population.size;
				let count = if nx == x && ny == y { size / 2 } else { 1 };
				City::decrease_population(cx, city, count, -1, false);
			}
			let tile = tile_at(cx.gs, nx, ny);
			if cx.gs.tiles[tile].has_colony() {
				let building = i32::from(cx.gs.tiles[tile].satellite_index());
				if let Some(colony) = cx.gs.colony_list.object(building) {
					MapBuilding::remove_colony(cx, colony, true);
				}
			}
			if cx.gs.tiles[tile].has_airfield(0) {
				let mut id = 0;
				while id <= cx.gs.unit_list.last {
					if let Some(aircraft) = find_unit(&cx.gs.unit_list, id)
						&& cx.gs.units[aircraft].x == nx
						&& cx.gs.units[aircraft].y == ny
						&& scenario::unit_type(cx.gs, cx.gs.units[aircraft].r#type).unit_class
							== UnitPrototype::AIR
					{
						remove_unit(cx, aircraft);
					}
					id += 1;
				}
				let building = i32::from(cx.gs.tiles[tile].satellite_index());
				if let Some(base) = cx.gs.airbase_list.object(building) {
					MapBuilding::remove_airbase(cx, base, true);
				}
			}
			if cx.gs.tiles[tile].has_radar(0) {
				Civ3World::clear_tower(cx, nx, ny);
			}
			if cx.gs.tiles[tile].has_outpost(0) {
				Civ3World::clear_outpost(cx, nx, ny);
			}
			if cx.gs.tiles[tile].has_barbarian_camp(0) {
				crate::map::Tile::clear_flags(cx, tile, 0, 0x80, -1, -1);
				let tribe = cx.gs.tiles[tile].barbarian_camp_id() as i16;
				release_tribe(cx.gs, tribe);
				cx.gs.tiles[tile].set_barbarian_camp_id(-1);
			}
			if !cx.gs.tiles[tile].has_city() {
				crate::map::Tile::clear_flags(cx, tile, 0, 3, nx, ny);
			}
			crate::map::Tile::clear_flags(cx, tile, 0, 0x3c, -1, -1);
			if !cx.gs.tiles[tile].has_city() && !cx.gs.tiles[tile].is_water() {
				crate::map::Tile::set_flags(cx, tile, 0, 0x40, nx, ny);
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
							&& !((kind == UnitPrototype::LAND || kind == UnitPrototype::SEA)
								&& hit_points(cx.gs, target) < 2)
							&& draw(cx.gs, 3) == 0
						{
							let orders = cx.gs.units[target].orders;
							if orders != Unit::FORTIFIED && orders != Unit::AIR_SUPERIORITY {
								Unit::set_orders(cx, target, Unit::NO_ORDERS);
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
			let terrain = cx.gs.tiles[tile].terrain_after_pollution(cx.gs);
			if terrain != -1 && terrain < 4 {
				Civ3World::safe_change_terrain(cx, terrain, nx, ny);
			}
			let owner = cx.gs.units[unit].owner;
			Leader::reveal_tile(cx, owner, nx, ny);
		}
		for player in 1..32 {
			if alive(cx.gs, player) && victims[player as usize] != 0 {
				let owner = cx.gs.units[unit].owner;
				Leader::count_aggression(cx.gs, owner, player, 8);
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
