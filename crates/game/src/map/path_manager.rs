//! The trade network (`path_manager`): its set-up, the test of whether two
//! cities are connected and whether a tile is connected to a city, the
//! recomputation of the players' connections between the cities by their
//! roads, the air and the sea, and the deleting destructors of the network
//! and of the path finder.

use civ3_base::vtable;
use civ3_engine::graphics::snippets::text_param_string;

use crate::biq::tech::Tech;
use crate::biq::worker_job::TerraformImprovement;
use crate::city::{City, CityRef, find_city};
use crate::interface::{Popup, PopupKind};
use crate::map::{Civ3World, TileRef};
use crate::net::multiplayer::is_multiplayer;
use crate::path_manager::{Connections, PathFlag, PathManager, PathStep};
use crate::player::Leader;
use crate::state::{Cx, GameState, scenario};
use crate::target_finder::TargetFinder;

const STR_HAVE_LUXURY: &[u8] = b"HAVE_LUXURY";
const STR_HAVE_RESOURCE: &[u8] = b"HAVE_RESOURCE";
const STR_HAVE_RESOURCE_NO_UNIT: &[u8] = b"HAVE_RESOURCE_NO_UNIT";

/// The game's map's tile at a city's place, by map_tile.
fn tile_of(gs: &GameState, city: CityRef) -> TileRef {
	let city_data = &gs.cities[city];
	let map = &gs.scenario.map;
	map.tile(
		gs,
		map.tile_index(i32::from(city_data.x), i32::from(city_data.y)),
	)
}

/// Before borders are assigned, founding a city on an existing road
/// preserves all road components if the owner knows how to build roads.
/// No territory or colony can supply resources during this pass.
pub(crate) struct ScenarioTrade {
	common_seas: bool,
	trades_clear: bool,
	/// Tiles reached from the first city in each neutral road component.
	pub(super) roads: Vec<Vec<TileRef>>,
}

impl ScenarioTrade {
	pub(super) fn for_placement(gs: &GameState) -> Option<Self> {
		let map = &gs.scenario.map;
		if gs.city_list.last != -1
			|| (0..Leader::COUNT).any(|p| {
				in_game(gs, p)
					&& !crate::city::knows_job_tech(gs, p as i32, TerraformImprovement::ROAD)
			})
			|| gs
				.scenario
				.cities
				.as_deref()?
				.iter()
				.any(|r| !gs.tiles[map.tile_at(gs, r.x, r.y)].has_road(gs, 0))
		{
			return None;
		}
		let mut explored = u32::MAX;
		for i in 0..i32::from(map.tile_count) {
			let tile = &gs.tiles[map.tile_unchecked(i)];
			if tile.territory() != 0 || tile.has_colony() || tile.connected_city != [-1; 32] {
				return None;
			}
			explored &= tile.explored;
		}
		// With no borders or blockades, a known water or city tile
		// is passable to every player with both navigation abilities.
		let common_seas = (1..Leader::COUNT).all(|p| {
			!in_game(gs, p)
				|| (explored & (1 << gs.players[p as usize].id) != 0
					&& Leader::has_tech_flag(gs, p as i32, Tech::SEA_TRADE)
					&& Leader::has_tech_flag(gs, p as i32, Tech::OCEAN_TRADE))
		});
		Some(Self {
			common_seas,
			trades_clear: false,
			roads: vec![Vec::new(); gs.scenario.city_count as usize],
		})
	}
}

/// Roads already partition the cities into disjoint groups. Joining two
/// groups by air or sea makes every pair connected, including the diagonal
/// (which the roads alone leave clear). Keep one label per slot until the
/// last join instead of rewriting the full square after each pair.
struct TradeGroups {
	labels: Vec<u16>,
	merged: [bool; 512],
}

impl TradeGroups {
	fn from_roads(roads: &[i16]) -> Self {
		let mut first = [u16::MAX; 512];
		let labels = roads
			.iter()
			.enumerate()
			.map(|(slot, &road)| {
				if road == -1 {
					return slot as u16;
				}
				let label = &mut first[road as usize];
				*label = (*label).min(slot as u16);
				*label
			})
			.collect();
		Self {
			labels,
			merged: [false; 512],
		}
	}

	fn join(&mut self, a: usize, b: usize) {
		let (to, from) = (self.labels[a], self.labels[b]);
		if from == to {
			return;
		}
		self.merged[to as usize] = true;
		for label in &mut self.labels {
			if *label == from {
				*label = to;
			}
		}
	}

	fn write(&self, net: &mut PathManager, players: u32) {
		let mask = players as i32;
		for (i, &label) in self.labels.iter().enumerate() {
			let row = &mut net.connections.0[i];
			for (cell, &other) in row.iter_mut().zip(&self.labels) {
				*cell = (*cell & !mask) | if label == other { mask } else { 0 };
			}
			if !self.merged[label as usize] {
				row[i] &= !mask;
			}
		}
	}

	fn air(&mut self, gs: &GameState, airports: &[(usize, usize, u32)], explored: &[bool]) {
		// Only the later airport needs to be explored. Once two earlier
		// airports of the same owner are joined, either one represents
		// both for every remaining destination.
		let mut origins = Vec::<(usize, usize)>::new();
		for (&(b, owner, _), &seen) in airports.iter().zip(explored) {
			let mut represented = false;
			if seen {
				for &(a, other) in &origins {
					if gs.players[other].at_war[owner] == 0 {
						self.join(a, b);
						represented |= owner == other;
					}
				}
			}
			if !represented {
				origins.push((b, owner));
			}
		}
	}

	fn ports_connected(&self, ports: &[(usize, CityRef)]) -> bool {
		ports.first().is_none_or(|&(first, _)| {
			ports
				.iter()
				.all(|&(i, _)| self.labels[i] == self.labels[first])
		})
	}

	fn sea(&mut self, cx: &mut Cx<'_>, player: i32, flags: u32, ports: &[(usize, CityRef)]) {
		// Preserve slot order: searches reuse the preceding path.
		let mut deferred = None;
		for (index, &(slot, a)) in ports.iter().enumerate() {
			for &(other, b) in &ports[index + 1..] {
				let gs = &*cx.gs;
				let a_owner = usize::from(gs.cities[a].owner);
				if self.labels[slot] == self.labels[other]
					|| gs.players[a_owner].at_war[usize::from(gs.cities[b].owner)] != 0
				{
					continue;
				}
				if sea_route_ruled_out(gs, player, flags, a, b) {
					if deferred.is_none_or(|(start, _)| start != a) {
						deferred = Some((a, b));
					}
					continue;
				}
				// The first miss exhausts the search. Its exact steps
				// matter only if another destination uses that start,
				// or if these are the arrays kept at the end of the pass.
				if let Some((start, first)) = deferred.take()
					&& start == a
				{
					sea_route(cx, player, flags, a, first);
				}
				if sea_route(cx, player, flags, a, b) {
					self.join(slot, other);
				}
			}
		}
		if let Some((a, b)) = deferred {
			sea_route(cx, player, flags, a, b);
		}
	}
}

/// Players with identical road and airport access can share the result
/// when no port needs a search or they can sail the same waters.
struct Routes {
	roads: Vec<i16>,
	explored: Vec<bool>,
	groups: TradeGroups,
	players: u32,
	search_seas: bool,
}

fn rebuild_connections(cx: &mut Cx<'_>, players: u32, avoid_enemy_units: bool) {
	if players == 0 {
		return;
	}
	if cx.gs.city_list.last == -1 {
		cx.gs.path_manager.clear_search_key();
		return;
	}
	let mut cities = Vec::new();
	let mut airports = Vec::new();
	let mut ports = Vec::new();
	let len = (cx.gs.city_list.last + 1) as usize;
	{
		let facilities = City::trade_facilities(cx.gs);
		for slot in 0..len {
			let Some(city) = cx.gs.city_list.object(slot as i32) else {
				continue;
			};
			let t = tile_of(cx.gs, city);
			cities.push((slot, t));
			let (by_air, by_sea) = facilities(city);
			if by_air {
				airports.push((
					slot,
					usize::from(cx.gs.cities[city].owner),
					cx.gs.tiles[t].explored,
				));
			}
			if by_sea {
				ports.push((slot, city));
			}
		}
	}

	let flags = PathFlag::KEEP_ARRAYS
		| PathFlag::SEA_TRADE
		| if avoid_enemy_units {
			PathFlag::NO_WAR_UNITS
		} else {
			0
		};
	let common_seas =
		!avoid_enemy_units && cx.gs.scenario_trade.as_ref().is_some_and(|s| s.common_seas);
	let mut routes = Vec::<Routes>::new();
	let mut roads = vec![-1i16; len];
	let mut explored = vec![false; airports.len()];
	// Keep the last player of each group as its representative. Searching
	// those in ascending order leaves the exact same final key and arrays.
	for p in (0..32).rev() {
		let bit = 1u32 << p;
		if players & bit == 0 {
			continue;
		}
		for &(slot, tile) in &cities {
			roads[slot] = cx.gs.tiles[tile].connected_city[p];
		}
		let known = 1u32 << (cx.gs.players[p].id as u32 & 31);
		for (seen, &(_, _, mask)) in explored.iter_mut().zip(&airports) {
			*seen = mask & known != 0;
		}
		if let Some(same) = routes
			.iter_mut()
			.find(|r| (!r.search_seas || common_seas) && r.roads == roads && r.explored == explored)
		{
			same.players |= bit;
			continue;
		}
		let mut groups = TradeGroups::from_roads(&roads);
		groups.air(cx.gs, &airports, &explored);
		routes.push(Routes {
			roads: roads.clone(),
			explored: explored.clone(),
			players: bit,
			search_seas: !groups.ports_connected(&ports),
			groups,
		});
	}
	for mut route in routes.into_iter().rev() {
		cx.gs.path_manager.clear_search_key();
		if route.search_seas {
			let player = 31 - route.players.leading_zeros() as i32;
			route.groups.sea(cx, player, flags, &ports);
		}
		route.groups.write(&mut cx.gs.path_manager, route.players);
	}
}

fn connection(net: &PathManager, i: i32, j: i32) -> &i32 {
	&net.connections.0[i as usize][j as usize]
}

fn connection_mut(net: &mut PathManager, i: i32, j: i32) -> &mut i32 {
	&mut net.connections.0[i as usize][j as usize]
}

/// A sea search has no unit. Which steps it can take depends only on the
/// player, the flags and the map, all fixed for this pass. If an exhausted
/// search reached a but missed b, no route from a can lead to b either.
fn sea_route_ruled_out(
	gs: &GameState,
	player: i32,
	flags: u32,
	origin: CityRef,
	destination: CityRef,
) -> bool {
	let net = &gs.path_manager;
	if net.key_player != player || net.key_flags != flags {
		return false;
	}
	let reached = |city: CityRef| {
		let city_data = &gs.cities[city];
		net.next_direction(i32::from(city_data.x), i32::from(city_data.y), 1) != 0
	};
	let frontier = net.kept_frontier.as_ref().expect("a kept sea search");
	frontier[0].next == 0 && reached(origin) && !reached(destination)
}

fn sea_route(
	cx: &mut Cx<'_>,
	player: i32,
	flags: u32,
	origin: CityRef,
	destination: CityRef,
) -> bool {
	let (origin, destination) = (&cx.gs.cities[origin], &cx.gs.cities[destination]);
	PathManager::compute_path(
		cx,
		i32::from(origin.x),
		i32::from(origin.y),
		i32::from(destination.x),
		i32::from(destination.y),
		None,
		player,
		flags,
		None,
	) > 0
}

impl TargetFinder {
	/// The fields its constructor sets: its dword at 0x18, which nothing else
	/// writes, and its building flags.
	pub fn new() -> Self {
		TargetFinder {
			vtable: vtable!(TARGET_FINDER_VTABLE),
			ability: 0,
			improvement_flags: 0,
			..TargetFinder::default()
		}
	}
}

impl PathManager {
	/// Without its arrays.
	pub fn new() -> Self {
		PathManager {
			vtable: vtable!(PATH_MANAGER_VTABLE),
			per_tile: None,
			kept_steps: None,
			kept_frontier: None,
			steps: None,
			frontier: None,
			..PathManager::default()
		}
	}

	/// Its arrays freed.
	pub fn destroy(&mut self) {
		self.close();
	}

	/// The original uses the player ID modulo 32 for its bit shift.
	pub fn are_cities_connected(
		&self,
		gs: &GameState,
		a: Option<CityRef>,
		b: Option<CityRef>,
		player: i32,
	) -> bool {
		let (Some(a), Some(b)) = (a, b) else {
			return false;
		};
		if a == b {
			return true;
		}
		let (ca, cb) = (&gs.cities[a], &gs.cities[b]);
		let players = if player == -1 {
			1u32 << (ca.owner & 31) | 1u32 << (cb.owner & 31)
		} else {
			1u32 << (player as u32 & 31)
		};
		let (row, column) = (ca.id as u32, cb.id as u32);
		*connection(self, row as i32, column as i32) as u32 & players != 0
	}

	/// Its arrays freed, where it has them (0x0057f2c0): the visits', and the
	/// two pairs of steps and frontiers.
	pub fn close(&mut self) {
		self.per_tile = None;
		self.kept_steps = None;
		self.kept_frontier = None;
		self.steps = None;
		self.frontier = None;
	}

	fn clear_search_key(&mut self) {
		self.key_x = -1;
		self.key_y = -1;
		self.key_unit = None;
		self.key_player = -1;
		self.key_flags = 0;
	}

	/// The game's trade net set up for the map: the search's key cleared; the
	/// arrays freed and made anew for the map's tiles, their records' counts
	/// none; and no connections.
	pub fn init(gs: &mut GameState) {
		gs.path_tile_memos.reset_arrays();
		let width = gs.scenario.map.width;
		let tiles = usize::from(gs.scenario.map.tile_count);
		let net = &mut gs.path_manager;
		net.map_width = width;
		net.clear_search_key();
		net.close();
		net.per_tile = Some(vec![0; tiles]);
		net.kept_steps = Some(vec![PathStep::default(); tiles]);
		net.kept_frontier = Some(vec![PathStep::default(); tiles]);
		net.kept_count = 0;
		net.steps = Some(vec![PathStep::default(); tiles]);
		net.frontier = Some(vec![PathStep::default(); tiles]);
		net.count = 0;
		net.connections = Connections::default();
	}

	/// The city that the tile at (x, y) is connected to for the city's
	/// owner, and that city connected to the city for its owner (connected,
	/// inlined). The original keeps the owner in the city argument's slot.
	pub fn is_city_connected_to(gs: &mut GameState, city: CityRef, x: i32, y: i32) -> bool {
		let owner = gs.cities[city].owner;
		let map = &gs.scenario.map;
		let t = map.tile(gs, map.tile_index(x, y));
		let Some(there) = find_city(
			&gs.city_list,
			i32::from(gs.tiles[t].connected_city[usize::from(owner)]),
		) else {
			return false;
		};
		if city == there {
			return true;
		}
		let (a, b) = (gs.cities[city].id, gs.cities[there].id);
		*connection(&gs.path_manager, a, b) as u32 & 1u32 << (owner & 31) != 0
	}

	/// A player's roads start at the first unlabelled city of each
	/// component. A partial rebuild clears just the old city's labels.
	fn rebuild_roads(cx: &mut Cx<'_>, player: i32, city: i32) {
		if cx.gs.scenario_trade.is_none() {
			for t in 0..i32::from(cx.gs.scenario.map.tile_count) {
				let tile = cx.gs.scenario.map.tile_unchecked(t);
				let connected = &mut cx.gs.tiles[tile].connected_city[player as usize];
				if city == -1 || i32::from(*connected) == city {
					*connected = -1;
				}
			}
		}
		for i in 0..=cx.gs.city_list.last {
			if let Some(a) = cx.gs.city_list.object(i)
				&& cx.gs.tiles[tile_of(cx.gs, a)].connected_city[player as usize] == -1
			{
				// The first player to reach an unclaimed road records the
				// component. Other players may join it on a later pass.
				if let Some(trade) = &cx.gs.scenario_trade
					&& !trade.roads[i as usize].is_empty()
				{
					for &tile in &trade.roads[i as usize] {
						cx.gs.tiles[tile].connected_city[player as usize] = i as i16;
					}
					continue;
				}
				let city_data = &cx.gs.cities[a];
				Self::connect_roads(cx, i32::from(city_data.x), i32::from(city_data.y), player);
			}
		}
	}

	/// A city added: for every player at peace with its owner, rebuild
	/// roads from the city its tile reached, or the new city itself.
	pub fn add_city(cx: &mut Cx<'_>, city: CityRef) {
		let tile = tile_of(cx.gs, city);
		let owner = usize::from(cx.gs.cities[city].owner);
		let mut players = 0;
		for k in 1..Leader::COUNT {
			if !in_game(cx.gs, k) || cx.gs.players[k as usize].at_war[owner] != 0 {
				continue;
			}
			let mut from = i32::from(cx.gs.tiles[tile].connected_city[k as usize]);
			if from == -1 {
				from = cx.gs.cities[city].id;
			}
			Self::rebuild_roads(cx, k as i32, from);
			players |= 1 << k;
		}
		rebuild_connections(cx, players, false);
		Self::recompute_all_trade(cx, false);
	}

	/// Each player in the game's connections recomputed, then the resources.
	pub fn modify_sea_air_net(cx: &mut Cx<'_>, avoid_enemy_units: i32) {
		Self::rebuild_trade(cx, avoid_enemy_units != 0, false);
	}

	pub(super) fn rebuild_trade(cx: &mut Cx<'_>, avoid_enemy_units: bool, quiet: bool) {
		let mut players = 0;
		for player in 1..Leader::COUNT {
			if in_game(cx.gs, player) {
				players |= 1 << player;
			}
		}
		rebuild_connections(cx, players, avoid_enemy_units);
		Self::recompute_all_trade(cx, quiet);
	}

	/// Rebuild the player's road labels when requested, then join cities
	/// by road, air and sea in that order.
	pub fn compute_city_net(
		cx: &mut Cx<'_>,
		player: i32,
		by_roads: bool,
		avoid_enemy_units: bool,
		city: i32,
	) {
		if by_roads {
			Self::rebuild_roads(cx, player, city);
		}
		rebuild_connections(cx, 1 << player, avoid_enemy_units);
	}

	/// Cities a and b joined for the player, and with them every city joined
	/// to b joined to a, and then every two cities joined to a joined to each
	/// other.
	pub fn connect_cities(gs: &mut GameState, player: i32, a: i32, b: i32) {
		let bit = 1u32 << (player as u32 & 31);
		let net = &mut gs.path_manager;
		let join = |net: &mut PathManager, i: i32, j: i32| {
			let c = connection_mut(net, i, j);
			*c = (*c as u32 | bit) as i32;
		};
		let joined = |net: &PathManager, i: i32, j: i32| *connection(net, i, j) as u32 & bit != 0;
		join(net, a, b);
		join(net, b, a);
		let last = gs.city_list.last;
		for k in 0..=last {
			if !joined(net, b, k) {
				continue;
			}
			join(net, a, k);
			join(net, k, a);
		}
		let group: Vec<_> = (0..=last).filter(|&i| joined(net, a, i)).collect();
		for &i in &group {
			for &j in &group {
				join(net, i, j);
			}
		}
	}

	/// For each player in the game but the barbarians, a road built or
	/// removed at (x, y): where the tile has a road the player may use, its
	/// neighbours' cities reached by road joined into one (the tiles of the
	/// others given the first's, and their connections joined), or the
	/// player's roads searched again where a neighbour's road reaches none;
	/// where it has none, the city its roads reached cleared from it, or the
	/// player's roads to that city searched again where its neighbours on
	/// them may be split without it. Then the resources.
	pub fn modify_road_net(cx: &mut Cx<'_>, x: i32, y: i32) {
		for player in 1u32..32 {
			let gs = &*cx.gs;
			if gs.game.active_players & 1u32 << (gs.players[player as usize].id as u32 & 31) == 0 {
				continue;
			}
			let pi = player as usize;
			let reached = |gs: &GameState, tile: TileRef| gs.tiles[tile].connected_city[pi];
			let here = gs.scenario.map.tile_at(gs, x, y);
			if !gs.tiles[here].has_road(gs, 0) {
				let city = i32::from(reached(gs, here));
				if city == -1 {
					continue;
				}
				let mut same = [false; 9];
				let mut count = 1;
				for d in 1..9 {
					let offset = offset_of(d);
					let map = &gs.scenario.map;
					let nx = map.wrap_x(x + offset.dx);
					let ny = map.wrap_y(y + offset.dy);
					if nx >= 0
						&& nx < map.width
						&& ny >= 0
						&& ny < map.height
						&& i32::from(reached(gs, map.tile_at(gs, nx, ny))) == city
					{
						count += 1;
						same[d as usize] = true;
					}
				}
				if count > 2 && !ring_joined(&same) {
					PathManager::compute_city_net(cx, player as i32, true, false, city);
					continue;
				}
				cx.gs.tiles[here].connected_city[pi] = -1;
				continue;
			}
			if !gs.tiles[here].is_trade_road(gs, 0) {
				continue;
			}
			let mut first: i32 = -1;
			let mut none_seen = false;
			let mut some_seen = false;
			let mut searched = false;
			let mut d = 1;
			while d < 9 && !searched {
				let offset = offset_of(d);
				d += 1;
				let map = &cx.gs.scenario.map;
				let mut nx = x + offset.dx;
				let mut ny = y + offset.dy;
				if map.wrap_flags & Civ3World::WRAPS_X != 0 {
					if nx < 0 {
						nx += map.width;
					} else if nx >= map.width {
						nx = (nx as u32).wrapping_sub(map.width as u32) as i32;
					}
				}
				if map.wrap_flags & Civ3World::WRAPS_Y != 0 {
					if ny < 0 {
						ny += map.height;
					} else if ny >= map.height {
						ny = (ny as u32).wrapping_sub(map.height as u32) as i32;
					}
				}
				if nx < 0 || nx >= map.width || ny < 0 || ny >= map.height {
					continue;
				}
				let gs = &*cx.gs;
				let tile = gs.scenario.map.tile_at(gs, nx, ny);
				if !gs.tiles[tile].is_trade_road(gs, player as u8) {
					continue;
				}
				let there = i32::from(reached(gs, tile));
				if first == -1 {
					first = there;
				}
				if there == -1 {
					none_seen = true;
					if some_seen {
						searched = true;
					}
					continue;
				}
				some_seen = true;
				if none_seen {
					searched = true;
					continue;
				}
				if first == there {
					continue;
				}
				for i in 0..u32::from(cx.gs.scenario.map.tile_count) {
					let tile = cx.gs.scenario.map.tile(cx.gs, i as i32);
					if i32::from(cx.gs.tiles[tile].connected_city[pi]) == there {
						cx.gs.tiles[tile].connected_city[pi] = first as i16;
					}
				}
				if *connection(&cx.gs.path_manager, first, there) as u32 & 1u32 << player == 0 {
					PathManager::connect_cities(cx.gs, player as i32, first, there);
				}
			}
			if searched {
				PathManager::compute_city_net(cx, player as i32, true, false, -1);
				continue;
			}
			cx.gs.tiles[here].connected_city[pi] = first as i16;
		}
		PathManager::recompute_all_trade(cx, false);
	}

	/// Until borders go up, city placement neither supplies resources nor
	/// makes deals. Once the starting accounts are clear they stay clear.
	fn reset_trades(gs: &mut GameState) -> bool {
		if gs.scenario_trade.as_ref().is_some_and(|s| s.trades_clear) {
			return false;
		}
		let players: Vec<_> = (1..Leader::COUNT).filter(|&p| in_game(gs, p)).collect();
		let mut pending = false;
		let mut g: u8 = 0;
		while i32::from(g) < gs.scenario.resource_count {
			let good = i32::from(g);
			g = g.wrapping_add(1);
			if !tradable(gs, good) {
				continue;
			}
			for &a in &players {
				spare_resources(gs, a)[good as usize] = 0;
				*trade_byte(gs, a, good, a, 0) = 0;
				for &b in &players {
					let promised = *trade_byte(gs, a, good, b, 0) != 0;
					*trade_byte(gs, a, good, b, 2) = u8::from(!promised);
					pending |= promised;
				}
			}
		}
		if let Some(trade) = &mut gs.scenario_trade {
			trade.trades_clear = !pending;
		}
		pending
	}

	/// The resources of the players' cities and their trades made anew from
	/// the tiles whose resources their roads reach; the trades the players
	/// can no longer keep cancelled; each city's happiness recomputed; and,
	/// unless `quiet`, the screen player told of its first luxury and its
	/// first strategic resource reached, with a unit it lets a city build.
	pub fn recompute_all_trade(cx: &mut Cx<'_>, quiet: bool) {
		let mut luxury = -1;
		let mut strategic = -1;
		let mut luxury_city = -1;
		let mut strategic_city = -1;
		let mut new_luxury = false;
		let mut new_strategic = false;
		let pending = Self::reset_trades(cx.gs);
		for k in 0..=cx.gs.city_list.last {
			if let Some(city) = find_city(&cx.gs.city_list, k) {
				cx.gs.cities[city].resources = 0;
			}
		}
		let screen = cx.ui.screen_player() as usize;
		let tiles = if cx.gs.city_list.last == -1 || cx.gs.scenario_trade.is_some() {
			0
		} else {
			i32::from(cx.gs.scenario.map.tile_count)
		};
		for i in 0..tiles {
			let gs = &*cx.gs;
			let tile = gs.scenario.map.tile(gs, i);
			let tile_data = &gs.tiles[tile];
			let owner: u8 = if tile_data.has_colony() {
				tile_data.satellite_owner(gs) as u32 as u8
			} else {
				tile_data.territory()
			};
			if owner == 0 {
				continue;
			}
			let city = i32::from(tile_data.connected_city[usize::from(owner)]);
			if city == -1 {
				continue;
			}
			let good = i32::from(tile_data.resource_visible_to(gs, i32::from(owner)) as u8);
			if good >= gs.scenario.resource_count || !tradable(gs, good) {
				continue;
			}
			PathManager::give_good(cx.gs, good, i32::from(owner), city);
			if i32::from(owner) != cx.ui.screen_player() || !cx.gs.players[screen].flags & 0x60 == 0
			{
				continue;
			}
			let goods = scenario::resource(cx.gs, good);
			if goods.is_luxury() {
				if cx.gs.players[screen].flags & TOLD_LUXURY != 0 {
					continue;
				}
				luxury = good;
				luxury_city = first_joined(cx.gs, city, owner);
				if luxury_city != -1 {
					new_luxury = true;
					cx.gs.players[screen].flags |= TOLD_LUXURY;
				}
			} else if goods.is_strategic() {
				if cx.gs.players[screen].flags & TOLD_STRATEGIC != 0 {
					continue;
				}
				strategic = good;
				strategic_city = first_joined(cx.gs, city, owner);
				if strategic_city != -1 {
					new_strategic = true;
					cx.gs.players[screen].flags |= TOLD_STRATEGIC;
				}
			}
		}
		// Giving goods can fulfil promises but never creates a new one.
		let mut g: u8 = 0;
		while pending && i32::from(g) < cx.gs.scenario.resource_count {
			let good = i32::from(g);
			g = g.wrapping_add(1);
			if !tradable(cx.gs, good) {
				continue;
			}
			for a in 1u32..32 {
				if !in_game(cx.gs, a) {
					continue;
				}
				for b in 1u32..32 {
					if !in_game(cx.gs, b)
						|| *trade_byte(cx.gs, a, good, b, 2) != 0
						|| *trade_byte(cx.gs, a, good, b, 1) == 0
					{
						continue;
					}
					*trade_byte(cx.gs, a, good, b, 0) = 0;
					*trade_byte(cx.gs, b, good, a, 0) = 0;
					*trade_byte(cx.gs, a, good, b, 2) = 1;
					*trade_byte(cx.gs, b, good, a, 2) = 1;
					let is_strategic = scenario::resource(cx.gs, good).is_strategic();
					let kind = if is_strategic {
						ITEM_STRATEGIC
					} else {
						ITEM_LUXURY
					};
					Leader::end_deal_giving_to(cx, b as i32, a as i32, kind, good, true);
				}
			}
		}
		for k in 0..=cx.gs.city_list.last {
			if let Some(city) = find_city(&cx.gs.city_list, k) {
				City::recompute_happiness(cx.gs, city);
			}
		}
		let tell = |gs: &GameState| {
			!quiet && gs.scenario.map.placing_scenario == 0 && !(is_multiplayer(gs))
		};
		let city_name = |gs: &GameState, k: i32| {
			let city =
				find_city(&gs.city_list, k).expect("a city the resources were found joined to");
			gs.cities[city].name.view().to_vec()
		};
		if new_luxury {
			cx.gs.players[screen].flags |= TOLD_LUXURY;
			if tell(cx.gs) {
				let mut popup = Popup::new(cx, PopupKind::Shared);
				let name = scenario::resource(cx.gs, luxury).name.view().to_vec();
				text_param(cx, 0, &name);
				let name = city_name(cx.gs, luxury_city);
				text_param(cx, 1, &name);
				show(cx, &mut popup, STR_HAVE_LUXURY);
				popup.release(cx);
			}
		}
		if !new_strategic {
			return;
		}
		cx.gs.players[screen].flags |= TOLD_STRATEGIC;
		if !tell(cx.gs) {
			return;
		}
		let mut popup = Popup::new(cx, PopupKind::Shared);
		let name = scenario::resource(cx.gs, strategic).name.view().to_vec();
		text_param(cx, 0, &name);
		let name = city_name(cx.gs, strategic_city);
		text_param(cx, 1, &name);
		for unit_type in 0..cx.gs.scenario.unit_type_count {
			for r in 0..3 {
				if scenario::unit_type(cx.gs, unit_type).required_resources[r] != strategic {
					continue;
				}
				let city = find_city(&cx.gs.city_list, strategic_city)
					.expect("the city told of the resource");
				if !City::can_build_unit(cx.gs, city, unit_type, true, false) {
					continue;
				}
				let name = scenario::unit_type(cx.gs, unit_type).name.view().to_vec();
				text_param(cx, 2, &name);
				show(cx, &mut popup, STR_HAVE_RESOURCE);
				popup.release(cx);
				return;
			}
		}
		show(cx, &mut popup, STR_HAVE_RESOURCE_NO_UNIT);
		popup.release(cx);
	}

	/// The resource `good` that the player's city `city` reaches: each of
	/// the player's cities joined to it has it; and where the player's
	/// capital is joined to it, a copy given to the first other player in the
	/// game that the player trades it to and that has a trade route to it,
	/// else kept for the player's own use, or counted spare where it has one.
	pub fn give_good(gs: &mut GameState, good: i32, player: i32, city: i32) {
		let from = find_city(&gs.city_list, city);
		for k in 0..=gs.city_list.last {
			let Some(to) = gs.city_list.object(k) else {
				continue;
			};
			let Some(from) = from else {
				continue;
			};
			if i32::from(gs.cities[to].owner) != player {
				continue;
			}
			if joined(gs, to, from, player) {
				gs.cities[to].resources |= 1u32 << (good as u32 & 31);
			}
		}
		let capital = find_city(&gs.city_list, gs.players[player as usize].capital);
		let (Some(capital), Some(from)) = (capital, from) else {
			return;
		};
		if !joined(gs, capital, from, player) {
			return;
		}
		let mut given = false;
		for q in 1u32..32 {
			if !in_game(gs, q) || given || q as i32 == player {
				continue;
			}
			if *trade_byte(gs, player as u32, good, q, 2) != 0
				|| *trade_byte(gs, player as u32, good, q, 1) != 0
			{
				continue;
			}
			if !Leader::can_trade_with(gs, player, q as i32, true) {
				continue;
			}
			given = true;
			*trade_byte(gs, player as u32, good, q, 2) = 1;
			*trade_byte(gs, q, good, player as u32, 2) = 1;
		}
		if given {
			return;
		}
		if *trade_byte(gs, player as u32, good, player as u32, 0) == 0 {
			*trade_byte(gs, player as u32, good, player as u32, 0) = 1;
			*trade_byte(gs, player as u32, good, player as u32, 1) = 1;
		} else {
			let spare = &mut spare_resources(gs, player as u32)[good as usize];
			*spare = spare.wrapping_add(1);
		}
	}
}

/// The neighbour's offset of each direction (neighbor_offset's 1 to 8).
#[derive(Clone, Copy)]
struct Offset {
	dx: i32,
	dy: i32,
}

fn offset_of(d: i32) -> Offset {
	let (dx_storage, dy_storage) = crate::map::map::neighbor_offset(d);
	Offset {
		dx: dx_storage,
		dy: dy_storage,
	}
}

/// Whether the neighbours that a tile's roads reached a city through (by
/// direction, 1 to 8) stay joined without the tile: false where they may be
/// split, as the original's test of the ring around it decides.
fn ring_joined(n: &[bool; 9]) -> bool {
	// The original's branches, by the labels of its jumps.
	enum At {
		N3Unset,
		N1,
		N5Unset,
		N5,
		N7,
	}
	if !n[1] && !n[5] {
		return false;
	}
	let (f1, f3, f7) = (n[1], n[3], n[7]);
	let mut at = if !f3 {
		if !f7 {
			return false;
		}
		if f1 { At::N1 } else { At::N3Unset }
	} else if !f7 {
		if f1 {
			At::N1
		} else {
			if n[8] {
				return false;
			}
			At::N3Unset
		}
	} else if f1 {
		At::N1
	} else {
		At::N3Unset
	};
	loop {
		at = match at {
			At::N3Unset => {
				if f3 {
					At::N5
				} else if n[2] {
					return false;
				} else {
					At::N5Unset
				}
			}
			At::N1 => {
				if f3 {
					At::N5
				} else {
					At::N5Unset
				}
			}
			At::N5Unset => {
				if n[5] {
					return true;
				}
				if n[4] {
					return false;
				}
				At::N7
			}
			At::N5 => {
				if n[5] {
					return true;
				}
				At::N7
			}
			At::N7 => {
				if f7 {
					return true;
				}
				return !n[6];
			}
		};
	}
}

/// A player's three bytes of resource_trades for a resource and another player
/// (or itself): whether it uses a copy it has (0), whether it has one of
/// its own to give (1), and whether that copy is spoken for (2) [guess: how
/// the three are read elsewhere]. A player's arrays exist whenever the
/// scenario has resources (Leader::allocate_arrays), which is when the
/// trades' loops run.
fn trade_byte(gs: &mut GameState, player: u32, good: i32, other: u32, k: u32) -> &mut u8 {
	let trades = gs.players[player as usize]
		.resource_trades
		.as_mut()
		.expect("a player's trades of the resources");
	&mut trades[((good as u32 * 32 + other) * 3 + k) as i32 as usize]
}

fn spare_resources(gs: &mut GameState, player: u32) -> &mut [u8] {
	gs.players[player as usize]
		.spare_resources
		.as_mut()
		.expect("a player's spare resources")
}

/// A deal's items of a strategic and a luxury resource, which a trade that
/// can no longer be kept cancels.
const ITEM_STRATEGIC: i32 = 5;
const ITEM_LUXURY: i32 = 6;
/// The player's flags that it has been told of its first luxury and its
/// first strategic resource.
const TOLD_LUXURY: u32 = 0x40;
const TOLD_STRATEGIC: u32 = 0x20;

fn in_game(gs: &GameState, player_slot: u32) -> bool {
	gs.game.active_players & 1u32 << (gs.players[player_slot as usize].id as u32 & 31) != 0
}

fn tradable(gs: &GameState, good: i32) -> bool {
	scenario::resource(gs, good).is_tradable()
}

/// Whether city `to` is joined to `from` for `player`, or for either city's
/// owner where `player` is -1, by the network's bits.
fn joined(gs: &GameState, from: CityRef, to: CityRef, player: i32) -> bool {
	if from == to {
		return true;
	}
	let (cf, ct) = (&gs.cities[from], &gs.cities[to]);
	let bits = if player == -1 {
		1u32 << (ct.owner & 31) | 1u32 << (cf.owner & 31)
	} else {
		1u32 << (player as u32 & 31)
	};
	*connection(&gs.path_manager, cf.id, ct.id) as u32 & bits != 0
}

/// The first city of the list that is the player's and joined to `city` (by
/// its own and the player's bits); its slot, or -1.
fn first_joined(gs: &GameState, city: i32, player: u8) -> i32 {
	for k in 0..=gs.city_list.last {
		let to = find_city(&gs.city_list, city);
		let from = gs.city_list.object(k);
		let (Some(from), Some(to)) = (from, to) else {
			continue;
		};
		if gs.cities[from].owner != player {
			continue;
		}
		let (cf, ct) = (&gs.cities[from], &gs.cities[to]);
		if from == to
			|| *connection(&gs.path_manager, cf.id, ct.id) as u32
				& (1u32 << (ct.owner & 31) | 1u32 << (cf.owner & 31))
				!= 0
		{
			return k;
		}
	}
	-1
}

fn text_param(cx: &mut Cx<'_>, index: u32, text: &[u8]) {
	text_param_string(cx.es, index, text, -1, -1);
}

/// A popup of the screen player's from the script's entry `key`.
fn show(cx: &mut Cx<'_>, popup: &mut Popup, key: &[u8]) {
	let flags = if is_multiplayer(cx.gs) {
		Popup::NONBLOCKING
	} else {
		0
	};
	popup.text(cx, key, -1, None, flags);
	popup.show(cx);
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_engine::state::EngineState;

	#[test]
	fn trade_groups_match_pairwise_connections() {
		let mut es = EngineState::new();
		let mut gs = GameState::new(&mut es);
		let mut result = PathManager::default();
		// Slots 1 and 5 have no airport. Two cities start without
		// roads, and the same owner has several possible origins.
		let roads = [0, 0, -1, 3, 3, -1, 6, 6];
		let airports = [
			(0, 1, 0),
			(2, 2, 0),
			(3, 2, 0),
			(4, 3, 0),
			(6, 1, 0),
			(7, 3, 0),
		];
		gs.city_list.last = roads.len() as i32 - 1;
		for war in 0..8 {
			for (i, (a, b)) in [(1, 2), (1, 3), (2, 3)].into_iter().enumerate() {
				gs.players[a].at_war[b] = (war >> i) & 1;
				gs.players[b].at_war[a] = (war >> i) & 1;
			}
			for seen in 0..1 << airports.len() {
				let explored: Vec<_> = (0..airports.len()).map(|i| seen & (1 << i) != 0).collect();
				let mut groups = TradeGroups::from_roads(&roads);
				groups.air(&gs, &airports, &explored);
				// Replace two players' old links, preserving the rest.
				let mask = (1 << 31) | (1 << 1);
				for (i, &road) in roads.iter().enumerate() {
					for (j, &other) in roads.iter().enumerate() {
						gs.path_manager.connections.0[i][j] =
							i32::from(i != j && road != -1 && road == other);
						result.connections.0[i][j] = (mask | 4) as i32;
					}
				}
				groups.write(&mut result, mask);
				for (i, &(a, owner, _)) in airports.iter().enumerate() {
					for j in i + 1..airports.len() {
						let (b, other, _) = airports[j];
						if explored[j]
							&& gs.players[owner].at_war[other] == 0
							&& gs.path_manager.connections.0[a][b] == 0
						{
							PathManager::connect_cities(&mut gs, 0, a as i32, b as i32);
						}
					}
				}
				for i in 0..roads.len() {
					for j in 0..roads.len() {
						let linked = gs.path_manager.connections.0[i][j] != 0;
						assert_eq!(
							result.connections.0[i][j] as u32,
							4 | if linked { mask } else { 0 },
							"war {war}, seen {seen}, slots {i} and {j}"
						);
					}
				}
			}
		}
	}

	/// Expected `ring_joined` results for all 256 neighbour masks, with bit
	/// `d - 1` of the index representing direction `d`.
	const RING_JOINED_TABLE: &[u8; 256] = b"\
		0000010100000101000011110000111100000000000000000000111100001111\
		0101010100000101110111111101111101010101000001011101111111011111\
		0000010100000101000001010000010100000000000000000000010100000101\
		0101010100000101110111111101111101010101000001011101111111011111";

	#[test]
	fn ring_joined_as_the_original_branches() {
		for m in 0..256u32 {
			let mut n = [false; 9];
			for (bit, connected) in n[1..].iter_mut().enumerate() {
				*connected = m >> bit & 1 != 0;
			}
			assert_eq!(
				ring_joined(&n),
				RING_JOINED_TABLE[m as usize] == b'1',
				"neighbours {m:#010b}"
			);
		}
	}
}
