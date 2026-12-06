//! A city's razing and losses: a city razed (C3X's City_raze), its ships
//! and aircraft lost with it, the trade network's routes through it
//! recomputed, its citizens taken (C3X's City_remove_population) and a
//! building sold (C3X's City_sell_improvement).
//!
//! The offsets of neighbor_offset stay in locals of their own, which
//! nothing reads after, as do the order's type and id that the sale asks of
//! the city.

use civ3_base::literals::source::{str_gcon_treasury, str_maintshort};
use civ3_base::x86::{bit, checked_div};
use civ3_engine::graphics::snippets::text_param_string;

use crate::biq::building::Building;
use crate::biq::unit_type::UnitType;
use crate::city::{City, CityRef, entry_at, knows_job_tech, nation_of};
use crate::id_list::{IdList, ListItem, deferred_delete};
use crate::interface::{Popup, PopupEnd, PopupKind};
use crate::map::map::neighbor_offset;
use crate::map::map_queries::nearest_city;
use crate::map::{Map, Tile, wrap_coord};
use crate::net::multiplayer::is_multiplayer;
use crate::player::Player;
use crate::replay::Replay;
use crate::source_literals::{str_facility_destroyed, str_resistanceends};
use crate::state::{Cx, GameState, find_city, find_unit, map, scenario};
use crate::trade_net::TradeNet;
use crate::unit::Unit;

const none: u32 = 0xFFFF_FFFF;
// The tiles of a city's area (neighbor_offset's first 21), and the
// features' bit of a tile in one (Tile::Flags' 2) [guess: what it means].
const area_tiles: i32 = 21;
const features: i32 = 2;
const area_feature: u32 = 0x20000;
// The overlays a razed city's tile loses: the road, and the railroad,
// where its owner lacks their worker jobs' techs; and all the overlays a
// city keeps.
const overlays: i32 = 0;
const road: u32 = 1;
const railroad: u32 = 2;
const city_overlays: u32 = 0x1000_001f;
const road_job: i32 = 3;
const railroad_job: i32 = 4;
// The replay's kinds of a city razed: in its owner's territory, or not.
const replay_razed_own: u8 = 3;
const replay_razed: u8 = 2;
// The unit classes of the units a city's loss despawns: its ships and its
// aircraft.
const sea: i32 = UnitType::sea;
const air: i32 = UnitType::air;
// The tech flag of the techs that let a sale's gold go into the production
// [guess: what the flag is], and the status bit a sale may set [guess: what
// it means].
const sale_tech: u32 = 0x40;
const sold: u32 = 0x10;

fn less_one(v: i32) -> i32 {
	let w = v - 1;
	if w < 0 { 0 } else { w }
}

/// The n-th tile around (x, y), by neighbor_offset's offsets at dx and dy,
/// through the map's wrap_x and wrap_y.
fn around(gs: &GameState, dx: &mut i32, dy: &mut i32, n: i32, x: i32, y: i32) -> (i32, i32) {
	let m = &gs.scenario.map;
	neighbor_offset(n, dx, dy);
	(m.wrap_x(x + *dx), m.wrap_y(y + *dy))
}

/// A slot of a list freed: its object handed to the deferred deletion and
/// the slot put first on the free list.
pub(crate) fn free_slot<H: ListItem>(
	deferred: &mut crate::id_list::DeferredDeletions,
	list: &mut IdList<H>,
	id: i32,
) {
	if id < 0 || id > list.last {
		return;
	}
	let free_head = list.free_head;
	let Some(slots) = list.slots.as_mut() else {
		return;
	};
	let slot = &mut slots[id as usize];
	let Some(item) = slot.item else {
		return;
	};
	deferred_delete(deferred, Some(item.deferred()));
	slot.item = None;
	slot.next_free = free_head;
	list.free_head = id;
	list.free_count += 1;
}

fn text(cx: &mut Cx<'_>, k: u32, s: &[u8]) {
	text_param_string(cx.es, k, s, none as i32, none as i32);
}

fn city_name(gs: &GameState, city: CityRef) -> Vec<u8> {
	gs.cities[city].name.view().to_vec()
}

impl City {
	/// An improvement lost, from a draw of a place to start among them: the
	/// first it has (not counting those it gets everywhere) that is not a
	/// wonder, small wonder, palace, aqueduct or hospital. To another
	/// `player` it is destroyed, and the screen's player told; to its owner,
	/// the first of those with a maintenance is sold for want of gold, its
	/// gold and (where the order can take them) its shields gained, and the
	/// screen's player told so on a game popup of the frame, or the other
	/// players in a network game. False where none goes.
	pub fn destroy_building(cx: &mut Cx<'_>, city: CityRef, player: i32) -> bool {
		const mp_request_sale: u32 = 0x20;
		let lost = |gs: &GameState, b: i32| {
			let bldg = scenario::building(gs, b);
			if bldg.characteristics & (Building::wonder | Building::small_wonder) != 0 {
				return false;
			}
			bldg.flags
				& (Building::center_of_empire
					| Building::allows_city_level_2
					| Building::allows_city_level_3)
				== 0
		};
		let count = cx.gs.scenario.building_count;
		let from = cx.gs.game.random.draw(count as u32) & 0xFFFF;
		let mut i = 0;
		while i < cx.gs.scenario.building_count {
			let b = (i + from) % cx.gs.scenario.building_count;
			i += 1;
			if !City::has_improvement(cx.gs, city, b, false) || !lost(cx.gs, b) {
				continue;
			}
			let owner = i32::from(cx.gs.cities[city].owner);
			if player != owner {
				City::add_or_remove_improvement(cx, city, b, 0, 0);
				let screen = cx.ui.screen_player();
				if player == screen || owner == screen {
					let name = city_name(cx.gs, city);
					text(cx, 0, &name);
					let building = scenario::building(cx.gs, b).name.view().to_vec();
					text(cx, 1, &building);
					let c = &cx.gs.cities[city];
					let (x, y) = (i32::from(c.x), i32::from(c.y));
					cx.ui
						.map_message(cx.gs, cx.es, x, y, str_facility_destroyed.get(), 0);
				}
				return true;
			}
			if City::improvement_maintenance(cx.gs, city, b) == 0 {
				continue;
			}
			let gold = City::improvement_gold(cx.gs, city, b);
			let p = &mut cx.gs.players[owner as usize];
			let total = gold + p.gold_rest + p.gold_key;
			p.set_treasury(total);
			if City::can_take_outside_shields(cx.gs, city, 0) {
				let shields = City::improvement_shields(cx.gs, city, b);
				if shields > 0 {
					let to = cx.gs.cities[city].shields + shields;
					City::set_shields(cx.gs, city, to);
				}
			}
			City::add_or_remove_improvement(cx, city, b, 0, 0);
			if i32::from(cx.gs.cities[city].owner) != cx.ui.screen_player() {
				return true;
			}
			if is_multiplayer(cx.gs) {
				let id = cx.gs.cities[city].id;
				let mp = &mut cx.gs.mp_object;
				mp.deferred_popup = mp_request_sale;
				mp.deferred_args[0] = b;
				mp.deferred_args[1] = id;
				mp.deferred_args[2] = -1;
				mp.deferred_args[3] = -1;
				return true;
			}
			let mut popup = Popup::new(cx, PopupKind::own);
			let building = scenario::building(cx.gs, b).name.view().to_vec();
			text(cx, 0, &building);
			let name = city_name(cx.gs, city);
			text(cx, 1, &name);
			popup.text(cx, str_maintshort.get(), -1, None, 0);
			let c = &cx.gs.cities[city];
			let (x, y) = (i32::from(c.x), i32::from(c.y));
			cx.ui.show_tile(cx.gs, cx.es, x, y);
			if popup.show(cx) == 1 {
				cx.ui
					.open_civilopedia(cx.gs, cx.es, str_gcon_treasury.get(), true);
			}
			popup.end(cx, PopupEnd::destroy);
			popup.release(cx);
			return true;
		}
		false
	}

	/// Its shields toward its order set to `shields`, at most the order's
	/// cost (City::order_cost inlined, asked again for the cap): the cost of
	/// an order of no known type is `shields`, the original's argument slot
	/// there.
	pub fn set_shields(gs: &mut GameState, city: CityRef, shields: i32) {
		let cost = |gs: &mut GameState| {
			let c = &gs.cities[city];
			let (owner, id) = (i32::from(c.owner), c.order.id);
			match c.order.r#type {
				City::nothing => 0,
				City::improvement => Player::improvement_cost(gs, owner, id, false),
				City::unit => Player::unit_cost(gs, owner, id, false),
				_ => shields,
			}
		};
		gs.cities[city].shields = if shields < cost(gs) {
			shields
		} else {
			cost(gs)
		};
	}

	/// Razed by `player` (C3X's City_raze): its citizens and its owner's
	/// orders of it, its ships and aircraft on its tile, its place in the
	/// players' cities by landmass and the units' cities, its owner's capital
	/// and spaceship, its buildings, area and counts, its slot and trade
	/// routes, its tile's road and railroad without their techs, the borders,
	/// the replay, its unhappiness to the nearest of its owner's cities where
	/// the owner razes it, and unless `ending` (a player's end, which razes
	/// its cities) its owner's end checked.
	///
	/// A landmass or an order past the players' and the game's arrays is
	/// counted in none.
	pub fn raze(cx: &mut Cx<'_>, city: CityRef, player: i32, ending: bool) {
		let (mut other_dx, mut other_dy) = (0, 0);
		let (mut dx, mut dy) = (0, 0);
		let gs = &mut *cx.gs;
		let c = &gs.cities[city];
		let level = c.culture_level;
		let id = c.id;
		let (x, y) = (i32::from(c.x), i32::from(c.y));
		let landmass = i32::from(gs.tiles[map::tile_at(gs, x, y)].get_landmass());
		let owner = i32::from(c.owner);
		let here = |gs: &GameState| map::tile_at(gs, x, y);
		{
			let t = &gs.tiles[here(gs)];
			t.has_railroad(gs, 0);
			t.has_road(gs, 0);
		}
		// Its unhappiness of the draft, of rushing and of propaganda, which
		// the nearest of its owner's cities takes where the owner razes it.
		let c = &gs.cities[city];
		let (draft, rush, propaganda) = (
			c.draft_unhappy_turns,
			c.rush_unhappy_turns,
			c.propaganda_unhappy,
		);
		let size = c.population.size;
		City::remove_population(cx, city, size, -1, false);

		// Its order no longer counts among its owner's.
		let gs = &mut *cx.gs;
		let order = gs.cities[city].order;
		let o = owner as usize;
		if order.r#type == City::improvement {
			if let Some(n) = entry_at(&mut gs.players[o].improvements_ordered, order.id) {
				*n -= 1;
			}
		} else if order.r#type == City::unit {
			if let Some(n) = entry_at(&mut gs.players[o].units_ordered, order.id) {
				*n -= 1;
			}
			Player::remove_unit_strategies(gs, owner, order.id, 1);
		}
		City::despawn_sea_and_air_units(cx, city, player);

		// The players' cities by landmass that it was, and the units whose
		// city it was.
		let gs = &mut *cx.gs;
		for k in 1..Player::count as usize {
			let q_id = gs.players[k].id;
			if gs.game.player_bits & bit(q_id) == 0 {
				continue;
			}
			let q = &mut gs.players[k];
			if let Some(at) = entry_at(&mut q.unknown_1608, landmass)
				&& *at == id
			{
				*at = -1;
			}
			if let Some(at) = entry_at(&mut q.unknown_160c, landmass)
				&& *at == id
			{
				*at = -1;
			}
		}
		let mut i = 0;
		while i <= gs.unit_list.last {
			if let Some(u) = find_unit(gs, i)
				&& gs.units[u].ai_city == id
			{
				gs.units[u].ai_city = -1;
			}
			i += 1;
		}

		// The capital: the spaceship lost, the owner's new capital.
		if gs.cities[city].id == crate::state::player(gs, u32::from(gs.cities[city].owner)).capital
		{
			Player::lose_spaceship(cx, owner, player);
			Player::choose_capital(cx, owner, Some(city));
		}
		let mut b = 0;
		while b < cx.gs.scenario.building_count {
			if City::has_improvement(cx.gs, city, b, false) {
				City::add_or_remove_improvement(cx, city, b, 0, 0);
			}
			b += 1;
		}
		let t = here(cx.gs);
		cx.gs.tiles[t].set_city(-1);

		// The tiles of its area: out of a city's area where no other city is
		// around them, and no longer its.
		for k in 0..area_tiles {
			let (ax, ay) = around(cx.gs, &mut dx, &mut dy, k, x, y);
			if !cx.gs.scenario.map.in_bounds(ax, ay) {
				continue;
			}
			let mut alone = true;
			for j in 0..area_tiles {
				let (bx, by) = around(cx.gs, &mut dx, &mut dy, j, ax, ay);
				if cx.gs.scenario.map.in_bounds(bx, by)
					&& cx.gs.tiles[map::tile_at(cx.gs, bx, by)].has_city()
				{
					alone = false;
				}
			}
			if alone {
				let t = map::tile_at(cx.gs, ax, ay);
				Tile::clear_flags(cx, t, features, area_feature, none as i32, none as i32);
			}
			let t = map::tile_at(cx.gs, ax, ay);
			if i32::from(cx.gs.tiles[t].city_area) == id {
				cx.gs.tiles[t].city_area = -1;
			}
		}

		// The counts of cities, its tile's, and its slot of the list.
		let gs = &mut *cx.gs;
		gs.players[o].city_count -= 1;
		if let Some(n) = entry_at(&mut gs.players[o].cities_on_landmass, landmass) {
			*n -= 1;
		}
		gs.game.city_count -= 1;
		if let Some(n) = entry_at(&mut gs.game.per_continent, landmass) {
			*n -= 1;
		}
		let t = here(gs);
		gs.tiles[t].set_unknown_24(1);
		free_slot(&mut gs.deferred_deletions, &mut gs.city_list, id);
		TradeNet::remove_city(cx, id, owner);

		// Its tile's road and railroad where the owner lacks their techs.
		if !knows_job_tech(cx.gs, owner, road_job) {
			let t = here(cx.gs);
			Tile::clear_flags(cx, t, overlays, road, x, y);
		}
		if !knows_job_tech(cx.gs, owner, railroad_job) {
			let t = here(cx.gs);
			Tile::clear_flags(cx, t, overlays, railroad, x, y);
		}

		Map::recompute_borders(cx);
		let c = &cx.gs.cities[city];
		let (cx_, cy_) = (i32::from(c.x), i32::from(c.y));
		cx.ui.refresh_map(cx.gs, cx.es, cx_, cy_, level + 1);
		let territory =
			u32::from(cx.gs.tiles[map::tile_at(cx.gs, cx_, cy_)].get_territory()) & 0xff;
		let kind = if territory as i32 == owner {
			replay_razed_own
		} else {
			replay_razed
		};
		let c = &cx.gs.cities[city];
		let (replay_owner, name) = (i32::from(c.owner), c.name.view().to_vec());
		Replay::add(
			cx.gs,
			kind,
			replay_owner,
			i32::from(c.x as i16),
			i32::from(c.y as i16),
			Some(&name),
			0,
		);

		// Every city's area marked again.
		let mut i = 0;
		while i <= cx.gs.city_list.last {
			let at = i;
			i += 1;
			let Some(other) = find_city(cx.gs, at) else {
				continue;
			};
			for k in 0..area_tiles {
				let o = &cx.gs.cities[other];
				let (ax, ay) = around(
					cx.gs,
					&mut other_dx,
					&mut other_dy,
					k,
					i32::from(o.x),
					i32::from(o.y),
				);
				if cx.gs.scenario.map.in_bounds(ax, ay) {
					let t = map::tile_at(cx.gs, ax, ay);
					Tile::set_flags(cx, t, features, area_feature, none as i32, none as i32);
				}
			}
		}

		// Razed by its owner: the nearest of its cities takes its
		// unhappiness.
		if owner == player
			&& let Some(near) = nearest_city(
				cx.gs,
				x,
				y,
				owner,
				none as i32,
				none as i32,
				none as i32,
				None,
			) {
			let n = &mut cx.gs.cities[near];
			n.draft_unhappy_turns += draft;
			n.rush_unhappy_turns += rush;
			n.propaganda_unhappy += propaganda;
		}
		{
			let t = here(cx.gs);
			Tile::clear_flags(cx, t, overlays, city_overlays, x, y);
			let tile = &cx.gs.tiles[t];
			tile.has_railroad(cx.gs, 0);
			tile.has_road(cx.gs, 0);
		}
		if !ending {
			Player::check_elimination(cx, owner, landmass, player, false);
		}
		for k in 1..Player::count {
			let q_id = crate::state::player(cx.gs, k).id;
			if cx.gs.game.player_bits & bit(q_id) != 0 {
				Player::recompute_landmasses(cx.gs, k as i32, true);
			}
		}

		// The map redrawn where the screen player has explored a tile of its
		// area, and always in a player's end.
		for k in 0..area_tiles {
			neighbor_offset(k, &mut dx, &mut dy);
			let m = &cx.gs.scenario.map;
			let c = &cx.gs.cities[city];
			let ax = wrap_coord(
				i32::from(c.x) + dx,
				m.width,
				m.wrap_flags & Map::wraps_x != 0,
			);
			let ay = wrap_coord(
				i32::from(c.y) + dy,
				m.height,
				m.wrap_flags & Map::wraps_y != 0,
			);
			if !m.in_bounds(ax, ay) {
				continue;
			}
			let viewer = crate::state::player(cx.gs, cx.ui.screen_player() as u32).id;
			if cx.gs.tiles[map::tile_at(cx.gs, ax, ay)].explored & bit(viewer) != 0 {
				cx.ui.redraw_map();
				return;
			}
		}
		if ending {
			cx.ui.redraw_map();
		}
	}

	/// Takes `count` of its citizens, each drawn at random among those of a
	/// race (any for -1), with its tiles' yields, food and happiness anew;
	/// with `count_nationals` each counted against its city's owner by its
	/// nation's player (relations' 17th). The number taken.
	///
	/// A nation that no player plays counts nothing, where the original
	/// writes the player before the players.
	pub fn remove_population(
		cx: &mut Cx<'_>,
		city: CityRef,
		count: i32,
		race: i32,
		count_nationals: bool,
	) -> i32 {
		let (mut own_dx, mut own_dy) = (0, 0);
		let (mut dx, mut dy) = (0, 0);
		if count <= 0 {
			return 0;
		}
		let mut removed = 0;
		let mut n = count;
		while n != 0 {
			n -= 1;
			let gs = &mut *cx.gs;
			// A citizen of the race (any for -1), from one drawn at random
			// on.
			let (mut specialist, mut resisting) = (false, false);
			let last = gs.cities[city].citizens.last;
			let start = gs.game.random.draw((last + 1) as u32) & 0xffff;
			if last < 0 {
				continue;
			}
			let span = last + 1;
			let mut z = None;
			for i in 0..=last {
				if let Some(at) = gs.cities[city].citizens.object((i + start) % span)
					&& (race == -1 || gs.citizens[at].race == race)
				{
					z = Some(at);
					break;
				}
			}
			let Some(z) = z else {
				continue;
			};

			let owner = i32::from(gs.cities[city].owner);
			if count_nationals {
				let nation = nation_of(gs, gs.citizens[z].race);
				if nation != owner && nation != -1 {
					gs.players[nation as usize].relations[owner as usize]
						[Player::units_lost as usize] += 1;
				}
			}
			// The tile it worked.
			let worked = i32::from(gs.citizens[z].tile);
			if worked != 0 {
				let c = &gs.cities[city];
				let (wx, wy) = around(gs, &mut dx, &mut dy, worked, i32::from(c.x), i32::from(c.y));
				if gs.scenario.map.in_bounds(wx, wy) {
					let t = map::tile_at(gs, wx, wy);
					gs.tiles[t].city_area = -1;
					City::add_or_remove_tile_yield(gs, city, worked, false);
				}
			}
			if gs.citizens[z].worker_type != gs.scenario.default_citizen {
				specialist = true;
			}
			if gs.citizens[z].status != 0 {
				resisting = true;
			}
			let index = gs.citizens[z].index;
			let c = &mut gs.cities[city];
			free_slot(&mut gs.deferred_deletions, &mut c.citizens, index);
			removed += 1;

			let level = City::size_level(gs, city);
			let c = &mut gs.cities[city];
			c.population.size = less_one(c.population.size);
			if specialist {
				c.population.specialists = less_one(c.population.specialists);
			}
			if resisting && i32::from(c.owner) == cx.ui.screen_player() {
				let left = City::resisting_citizens(cx.gs, city, -1);
				if left == 0 {
					let name = cx.gs.cities[city].name.view().to_vec();
					text(cx, 0, &name);
					let c = &cx.gs.cities[city];
					let (x, y) = (i32::from(c.x), i32::from(c.y));
					cx.ui
						.map_message(cx.gs, cx.es, x, y, str_resistanceends.get(), 1);
				}
			}
			// A city of another level keeps the food a building that doubles
			// its growth lets it keep, else none.
			let gs = &mut *cx.gs;
			if City::size_level(gs, city) != level {
				let mut granaries = 0;
				let mut b = 0;
				while b < gs.scenario.building_count {
					if City::has_improvement(gs, city, b, true)
						&& !City::improvement_obsolete(gs, city, b)
						&& scenario::building(gs, b).flags & Building::doubles_city_growth != 0
					{
						granaries += 1;
					}
					b += 1;
				}
				if granaries > 0 {
					let factor =
						Player::food_cost_factor(gs, i32::from(gs.cities[city].owner), false);
					let at = City::size_level(gs, city);
					let kept = (((factor as u32).wrapping_mul((at + 1) as u32)) << 1) as i32 / 2;
					let c = &mut gs.cities[city];
					c.food = if c.food < kept { c.food } else { kept };
				} else {
					gs.cities[city].food = 0;
				}
			}

			// Its tiles' yields anew.
			gs.cities[city].tile_yields = [0; 3];
			let c = &gs.cities[city];
			let (ox, oy) = around(
				gs,
				&mut own_dx,
				&mut own_dy,
				0,
				i32::from(c.x),
				i32::from(c.y),
			);
			if gs.scenario.map.in_bounds(ox, oy) {
				for k in 0..3 {
					let v = City::tile_yield_at(gs, city, k, ox, oy);
					gs.cities[city].tile_yields[k as usize] += v;
				}
			}
			for t in 1..area_tiles {
				if City::tile_in_area(gs, city, t) {
					City::add_or_remove_tile_yield(gs, city, t, true);
				}
			}
			City::update_food_consumption(gs, city);
			City::recompute_production(gs, city);
			City::recompute_commerce(gs, city);
			City::recompute_happiness(gs, city);
			City::assign_citizens(gs, city, 1);
		}
		removed
	}

	/// Sells an improvement (C3X's City_sell_improvement): its owner gets its
	/// cost over the RULE's shield cost in gold, and with a tech of flag 0x40
	/// a quarter of its cost goes into an order that is not an improvement
	/// other than a plain one (with `set_status`'s byte, status bit 4 set).
	/// `set_status`'s whole dword is the cost of an order of no known type,
	/// the original's local that its inlined order_cost leaves unset. The
	/// order's type and id are locals.
	pub fn sell_improvement(cx: &mut Cx<'_>, city: CityRef, building: i32, set_status: u32) {
		let (mut type_at, mut id_at) = (0, 0);
		let gs = &mut *cx.gs;
		let owner = i32::from(gs.cities[city].owner);
		let cost = |gs: &mut GameState, b: i32| Player::improvement_cost(gs, owner, b, false);
		let plain =
			|gs: &mut GameState, b: i32| Player::improvement_is_plain(gs, owner, b) as u8 != 0;
		// The cost of its order, as the original inlines City::order_cost.
		let order_cost = |gs: &mut GameState| {
			let order = gs.cities[city].order;
			match order.r#type {
				City::nothing => 0,
				City::improvement => Player::improvement_cost(gs, owner, order.id, false),
				City::unit => Player::unit_cost(gs, owner, order.id, false),
				_ => set_status as i32,
			}
		};

		// The gold: its cost over the RULE's shield cost in gold.
		let full = cost(gs, building);
		let gold = checked_div(
			full,
			gs.scenario.rules.shield_cost_in_gold,
			"City::sell_improvement",
		);
		let p = &mut gs.players[owner as usize];
		let total = p.gold_rest + p.gold_key + gold;
		p.set_treasury(total);

		// With a tech of the flag, a quarter of its cost goes into the
		// production of an order that is no improvement other than a plain
		// one.
		let into_production = (|| {
			let order = gs.cities[city].order;
			if order.r#type == City::improvement && !plain(gs, order.id) {
				return false;
			}
			if !Player::knows_tech_with_flags(gs, owner, sale_tech) {
				return false;
			}
			gs.cities[city].get_order(Some(&mut type_at), Some(&mut id_at));
			!(type_at == City::improvement && !plain(gs, id_at))
		})();
		if into_production {
			let shields = cost(gs, building) / 4;
			if shields > 0 {
				if set_status as u8 != 0 {
					gs.cities[city].status |= sold;
				}
				let total = gs.cities[city].shields + shields;
				gs.cities[city].shields = if total < order_cost(gs) {
					total
				} else {
					order_cost(gs)
				};
			}
		}
		City::add_or_remove_improvement(cx, city, building, 0, 0);
	}

	/// Its ships and aircraft on its tile despawned, for `player`.
	pub fn despawn_sea_and_air_units(cx: &mut Cx<'_>, city: CityRef, player: i32) {
		let mut i = 0;
		while i <= cx.gs.unit_list.last {
			let at = i;
			i += 1;
			let Some(u) = find_unit(cx.gs, at) else {
				continue;
			};
			let (unit, c) = (&cx.gs.units[u], &cx.gs.cities[city]);
			if unit.x != i32::from(c.x) || unit.y != i32::from(c.y) {
				continue;
			}
			let kind = scenario::unit_type(cx.gs, unit.r#type).unit_class;
			if kind != air && kind != sea {
				continue;
			}
			if is_multiplayer(cx.gs) {
				let id = unit.id;
				cx.ui.despawn(cx.gs, cx.es, id, player, 0, 0, 0, 0);
			} else {
				Unit::despawn(cx, u, player, false, false, false, false, false, false);
			}
		}
	}
}

impl TradeNet {
	/// A city removed: the connections of each player in the game (or the
	/// city's owner) that is not at war with the owner recomputed. The
	/// connections are the game's trade network's; the resources the
	/// network's, which is the game's.
	pub fn remove_city(cx: &mut Cx<'_>, city: i32, player: i32) {
		for k in 1..Player::count {
			let q = crate::state::player(cx.gs, k);
			if cx.gs.game.player_bits & bit(q.id) == 0 && player != k as i32 {
				continue;
			}
			if q.at_war[player as usize] != 0 {
				continue;
			}
			TradeNet::recompute_player_connections(cx, k as i32, true, false, city);
		}
		TradeNet::recompute_resources(cx, false);
	}

	/// A city added: the connections of each player in the game that is not
	/// at war with its owner recomputed from the city its tile connects to
	/// for the player, or from the city itself, then the network's
	/// resources.
	pub fn add_city(cx: &mut Cx<'_>, city: CityRef) {
		for k in 1..Player::count {
			let q = crate::state::player(cx.gs, k);
			if cx.gs.game.player_bits & bit(q.id) == 0 {
				continue;
			}
			let c = &cx.gs.cities[city];
			if q.at_war[usize::from(c.owner)] != 0 {
				continue;
			}
			let t = map::tile_at(cx.gs, i32::from(c.x), i32::from(c.y));
			let mut from = i32::from(cx.gs.tiles[t].connected_city[k as usize]);
			if from == -1 {
				from = c.id;
			}
			TradeNet::recompute_player_connections(cx, k as i32, true, false, from);
		}
		TradeNet::recompute_resources(cx, false);
	}
}
