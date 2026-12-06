//! The trade network (`trade_net`): its set-up, the test of whether two
//! cities are connected and whether a tile is connected to a city, the
//! recomputation of the players' connections between the cities by their
//! roads, the air and the sea, and the deleting destructors of the network
//! and of the path finder.

use civ3_base::vtable;
use civ3_engine::graphics::snippets::text_param_string;

use crate::city::{City, CityRef, find_city};
use crate::interface::{Popup, PopupKind};
use crate::map::{Map, TileRef};
use crate::net::multiplayer::is_multiplayer;
use crate::path_finder::PathFinder;
use crate::player::Player;
use crate::player::player_queries::{array_at, array_at_mut};
use crate::state::{Cx, GameState, scenario};
use crate::trade_net::{Connections, PathFlag, PathStep, TradeNet};

civ3_base::string!(str_have_luxury = b"HAVE_LUXURY");
civ3_base::string!(str_have_resource = b"HAVE_RESOURCE");
civ3_base::string!(str_have_resource_no_unit = b"HAVE_RESOURCE_NO_UNIT");

/// The game's map's tile at a city's place, by map_tile.
fn tile_of(gs: &GameState, city: CityRef) -> TileRef {
	let c = &gs.cities[city];
	let map = &gs.scenario.map;
	map.tile(gs, map.tile_index(i32::from(c.x), i32::from(c.y)))
}

/// The passes of the recomputation: the roads, the air and the sea.
const roads: i32 = 0;
const air: i32 = 1;
const sea: i32 = 2;

fn connection(net: &TradeNet, i: i32, j: i32) -> &i32 {
	&net.connections.0[i as usize][j as usize]
}

fn connection_mut(net: &mut TradeNet, i: i32, j: i32) -> &mut i32 {
	&mut net.connections.0[i as usize][j as usize]
}

impl PathFinder {
	/// The fields its constructor sets: its dword at 0x18, which nothing else
	/// writes, and its building flags.
	pub fn new() -> Self {
		PathFinder {
			vtable: vtable!(path_finder_vtable),
			ability: 0,
			improvement_flags: 0,
			..PathFinder::default()
		}
	}

	/// It holds nothing to release; the game's one is a member of its state,
	/// which the deletion of flag 1 leaves to its owner.
	pub fn scalar_deleting_destructor(&mut self, flags: u32) {}
}

impl TradeNet {
	/// Without its arrays.
	pub fn new() -> Self {
		TradeNet {
			vtable: vtable!(trade_net_vtable),
			per_tile: None,
			kept_steps: None,
			kept_frontier: None,
			steps: None,
			frontier: None,
			..TradeNet::default()
		}
	}

	/// Its arrays freed.
	pub fn destroy(&mut self) {
		self.free_arrays();
	}

	/// The original uses the player ID modulo 32 for its bit shift.
	pub fn connected(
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
	pub fn free_arrays(&mut self) {
		self.per_tile = None;
		self.kept_steps = None;
		self.kept_frontier = None;
		self.steps = None;
		self.frontier = None;
	}

	/// Its destructor; the game's one is a member of its state, which the
	/// deletion of flag 1 leaves to its owner.
	pub fn scalar_deleting_destructor(&mut self, flags: u32) {
		self.destroy();
	}

	/// The game's trade net set up for the map: the search's key cleared; the
	/// arrays freed and made anew for the map's tiles, their records' counts
	/// none; and no connections.
	pub fn set_up(gs: &mut GameState) {
		let width = gs.scenario.map.width;
		let tiles = usize::from(gs.scenario.map.tile_count);
		let net = &mut gs.trade_net;
		net.map_width = width;
		net.key_x = -1;
		net.key_y = -1;
		net.key_unit = None;
		net.key_player = -1;
		net.key_flags = 0;
		net.free_arrays();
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
	pub fn tile_connected(gs: &mut GameState, city: CityRef, x: i32, y: i32) -> bool {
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
		*connection(&gs.trade_net, a, b) as u32 & 1u32 << (owner & 31) != 0
	}

	/// Each other player in the game's connections recomputed, then the
	/// resources.
	pub fn recompute_city_connections(cx: &mut Cx<'_>, avoid_enemy_units: i32) {
		for p in 1u32..32 {
			if cx.gs.game.player_bits & 1u32 << (cx.gs.players[p as usize].id as u32 & 31) != 0 {
				TradeNet::recompute_player_connections(
					cx,
					p as i32,
					false,
					avoid_enemy_units != 0,
					-1,
				);
			}
		}
		TradeNet::recompute_resources(cx, false);
	}

	/// The player's connections made anew: none; then where `by_roads`, the
	/// tiles' cities of the player's roads cleared (of every city, or of
	/// `city` alone) and searched again from each city whose tile has none;
	/// the cities whose tiles' road reach the same city connected, both
	/// ways; then, of the cities that can trade by air and by sea, those of
	/// players not at war with each other joined, by air where the player
	/// has explored the other's tile, by sea where the path search finds a
	/// route (and where `avoid_enemy_units`, none onto a tile an enemy's
	/// units hold).
	pub fn recompute_player_connections(
		cx: &mut Cx<'_>,
		player: i32,
		by_roads: bool,
		avoid_enemy_units: bool,
		city: i32,
	) {
		let bit = 1u32 << (player as u32 & 31);
		let net = &mut cx.gs.trade_net;
		net.key_x = -1;
		net.key_y = -1;
		net.key_unit = None;
		net.key_player = -1;
		net.key_flags = 0;
		let last = cx.gs.city_list.last;
		for i in 0..=last {
			for j in 0..=last {
				let c = connection_mut(&mut cx.gs.trade_net, i, j);
				*c = (*c as u32 & !bit) as i32;
			}
		}
		for pass in roads..=sea {
			if pass == roads {
				if by_roads {
					for t in 0..u32::from(cx.gs.scenario.map.tile_count) {
						let tile = cx.gs.scenario.map.tile(cx.gs, t as i32);
						let connected = &mut cx.gs.tiles[tile].connected_city[player as usize];
						if city == -1 || i32::from(*connected) == city {
							*connected = -1;
						}
					}
					let mut i = 0;
					while i <= cx.gs.city_list.last {
						if let Some(a) = cx.gs.city_list.object(i)
							&& cx.gs.tiles[tile_of(cx.gs, a)].connected_city[player as usize] == -1
						{
							let (ax, ay) =
								(i32::from(cx.gs.cities[a].x), i32::from(cx.gs.cities[a].y));
							TradeNet::set_unit_path(
								cx,
								ax,
								ay,
								-1,
								-1,
								None,
								player,
								PathFlag::roads_only,
								None,
							);
						}
						i += 1;
					}
				}
				let gs = &mut *cx.gs;
				let mut i = 0;
				while i <= gs.city_list.last {
					let Some(a) = gs.city_list.object(i) else {
						i += 1;
						continue;
					};
					let reached = gs.tiles[tile_of(gs, a)].connected_city[player as usize];
					if reached == -1 {
						i += 1;
						continue;
					}
					let mut j = i + 1;
					while j <= gs.city_list.last {
						if let Some(b) = gs.city_list.object(j)
							&& gs.tiles[tile_of(gs, b)].connected_city[player as usize] == reached
						{
							let c = connection_mut(&mut gs.trade_net, i, j);
							*c = (*c as u32 | bit) as i32;
							let c = connection_mut(&mut gs.trade_net, j, i);
							*c = (*c as u32 | bit) as i32;
						}
						j += 1;
					}
					i += 1;
				}
				continue;
			}
			let by_air = pass == air;
			let can_trade = |gs: &GameState, k: CityRef| {
				if by_air {
					City::can_trade_via_air(gs, k)
				} else {
					City::can_trade_via_water(gs, k)
				}
			};
			let mut i = 0;
			while i <= cx.gs.city_list.last {
				let slot = i;
				i += 1;
				let Some(a) = cx.gs.city_list.object(slot) else {
					continue;
				};
				if !can_trade(cx.gs, a) {
					continue;
				}
				let mut j = slot + 1;
				while j <= cx.gs.city_list.last {
					let other = j;
					j += 1;
					let gs = &*cx.gs;
					let Some(b) = gs.city_list.object(other) else {
						continue;
					};
					let a_owner = usize::from(gs.cities[a].owner);
					if gs.players[a_owner].at_war[usize::from(gs.cities[b].owner)] != 0 {
						continue;
					}
					if !can_trade(gs, b)
						|| *connection(&gs.trade_net, slot, other) as u32 & bit != 0
					{
						continue;
					}
					if by_air {
						let id = gs.players[player as usize].id as u32;
						if gs.tiles[tile_of(gs, b)].explored & 1u32 << (id & 31) == 0 {
							continue;
						}
					} else {
						let flags = PathFlag::keep_arrays
							| PathFlag::sea_trade | if avoid_enemy_units {
							PathFlag::no_war_units
						} else {
							0
						};
						let (ax, ay) = (i32::from(gs.cities[a].x), i32::from(gs.cities[a].y));
						let (bx, by) = (i32::from(gs.cities[b].x), i32::from(gs.cities[b].y));
						let length =
							TradeNet::set_unit_path(cx, ax, ay, bx, by, None, player, flags, None);
						if length <= 0 {
							continue;
						}
					}
					TradeNet::join_connections(cx.gs, player, slot, other);
				}
			}
		}
	}

	/// Cities a and b joined for the player, and with them every city joined
	/// to b joined to a, and then every two cities joined to a joined to each
	/// other.
	pub fn join_connections(gs: &mut GameState, player: i32, a: i32, b: i32) {
		let bit = 1u32 << (player as u32 & 31);
		let net = &mut gs.trade_net;
		let join = |net: &mut TradeNet, i: i32, j: i32| {
			let c = connection_mut(net, i, j);
			*c = (*c as u32 | bit) as i32;
		};
		let joined = |net: &TradeNet, i: i32, j: i32| *connection(net, i, j) as u32 & bit != 0;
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
		for i in 0..=last {
			for j in 0..=last {
				if !joined(net, a, i) || !joined(net, a, j) {
					continue;
				}
				join(net, i, j);
				join(net, j, i);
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
	pub fn road_changed(cx: &mut Cx<'_>, x: i32, y: i32) {
		for p in 1u32..32 {
			let gs = &*cx.gs;
			if gs.game.player_bits & 1u32 << (gs.players[p as usize].id as u32 & 31) == 0 {
				continue;
			}
			let pi = p as usize;
			let reached = |gs: &GameState, t: TileRef| gs.tiles[t].connected_city[pi];
			let here = gs.scenario.map.tile_at(gs, x, y);
			if gs.tiles[here].has_road(gs, 0) as u8 == 0 {
				let city = i32::from(reached(gs, here));
				if city == -1 {
					continue;
				}
				let mut same = [false; 9];
				let mut count = 1;
				for d in 1..9 {
					let o = offset_of(d);
					let map = &gs.scenario.map;
					let nx = map.wrap_x(x + o.dx);
					let ny = map.wrap_y(y + o.dy);
					if nx >= 0
						&& nx < map.width && ny >= 0
						&& ny < map.height && i32::from(reached(gs, map.tile_at(gs, nx, ny))) == city
					{
						count += 1;
						same[d as usize] = true;
					}
				}
				if count > 2 && !ring_joined(&same) {
					TradeNet::recompute_player_connections(cx, p as i32, true, false, city);
					continue;
				}
				cx.gs.tiles[here].connected_city[pi] = -1;
				continue;
			}
			if !gs.tiles[here].has_road_for(gs, 0) {
				continue;
			}
			let mut first: i32 = -1;
			let mut none_seen = false;
			let mut some_seen = false;
			let mut searched = false;
			let mut d = 1;
			while d < 9 && !searched {
				let o = offset_of(d);
				d += 1;
				let map = &cx.gs.scenario.map;
				let mut nx = x + o.dx;
				let mut ny = y + o.dy;
				if map.wrap_flags & Map::wraps_x != 0 {
					if nx < 0 {
						nx += map.width;
					} else if nx >= map.width {
						nx = (nx as u32).wrapping_sub(map.width as u32) as i32;
					}
				}
				if map.wrap_flags & Map::wraps_y != 0 {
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
				let t = gs.scenario.map.tile_at(gs, nx, ny);
				if !gs.tiles[t].has_road_for(gs, p as u8) {
					continue;
				}
				let there = i32::from(reached(gs, t));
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
					let t = cx.gs.scenario.map.tile(cx.gs, i as i32);
					if i32::from(cx.gs.tiles[t].connected_city[pi]) == there {
						cx.gs.tiles[t].connected_city[pi] = first as i16;
					}
				}
				if *connection(&cx.gs.trade_net, first, there) as u32 & 1u32 << p == 0 {
					TradeNet::join_connections(cx.gs, p as i32, first, there);
				}
			}
			if searched {
				TradeNet::recompute_player_connections(cx, p as i32, true, false, -1);
				continue;
			}
			cx.gs.tiles[here].connected_city[pi] = first as i16;
		}
		TradeNet::recompute_resources(cx, false);
	}

	/// The resources of the players' cities and their trades made anew from
	/// the tiles whose resources their roads reach; the trades the players
	/// can no longer keep cancelled; each city's happiness recomputed; and,
	/// unless `quiet`, the screen player told of its first luxury and its
	/// first strategic resource reached, with a unit it lets a city build.
	pub fn recompute_resources(cx: &mut Cx<'_>, quiet: bool) {
		let mut luxury = -1;
		let mut strategic = -1;
		let mut luxury_city = -1;
		let mut strategic_city = -1;
		let mut new_luxury = false;
		let mut new_strategic = false;
		let mut g: u8 = 0;
		while i32::from(g) < cx.gs.scenario.resource_count {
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
					if !in_game(cx.gs, b) {
						continue;
					}
					set_trade_byte(cx.gs, a, good, b, 2, 1);
					if a == b {
						if let Some(spare) = spare_resource(cx.gs, a, good) {
							*spare = 0;
						}
						set_trade_byte(cx.gs, a, good, a, 0, 0);
					} else if trade_byte(cx.gs, a, good, b, 0) != 0 {
						set_trade_byte(cx.gs, a, good, b, 2, 0);
					}
				}
			}
		}
		for k in 0..=cx.gs.city_list.last {
			if let Some(city) = find_city(&cx.gs.city_list, k) {
				cx.gs.cities[city].resources = 0;
			}
		}
		let screen = cx.ui.screen_player() as usize;
		for i in 0..u32::from(cx.gs.scenario.map.tile_count) {
			let gs = &*cx.gs;
			let tile = gs.scenario.map.tile(gs, i as i32);
			let t = &gs.tiles[tile];
			let owner: u8 = if t.has_colony() {
				t.building_owner(gs) as u32 as u8
			} else {
				t.get_territory()
			};
			if owner == 0 {
				continue;
			}
			// A territory past the players, or a colony's flag whose colony
			// the list lacks (owner -1), has no city connected.
			let city = t
				.connected_city
				.get(usize::from(owner))
				.map_or(-1, |&c| i32::from(c));
			if city == -1 {
				continue;
			}
			let good = i32::from(t.resource_visible_to(gs, i32::from(owner)) as u8);
			if good >= gs.scenario.resource_count || !tradable(gs, good) {
				continue;
			}
			TradeNet::connect_resource(cx.gs, good, i32::from(owner), city);
			if i32::from(owner) != cx.ui.screen_player() || !cx.gs.players[screen].flags & 0x60 == 0
			{
				continue;
			}
			let goods = scenario::resource(cx.gs, good);
			if goods.is_luxury() {
				if cx.gs.players[screen].flags & told_luxury != 0 {
					continue;
				}
				luxury = good;
				luxury_city = first_joined(cx.gs, city, owner);
				if luxury_city != -1 {
					new_luxury = true;
					cx.gs.players[screen].flags |= told_luxury;
				}
			} else if goods.is_strategic() {
				if cx.gs.players[screen].flags & told_strategic != 0 {
					continue;
				}
				strategic = good;
				strategic_city = first_joined(cx.gs, city, owner);
				if strategic_city != -1 {
					new_strategic = true;
					cx.gs.players[screen].flags |= told_strategic;
				}
			}
		}
		let mut g: u8 = 0;
		while i32::from(g) < cx.gs.scenario.resource_count {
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
						|| trade_byte(cx.gs, a, good, b, 2) != 0
						|| trade_byte(cx.gs, a, good, b, 1) == 0
					{
						continue;
					}
					set_trade_byte(cx.gs, a, good, b, 0, 0);
					set_trade_byte(cx.gs, b, good, a, 0, 0);
					set_trade_byte(cx.gs, a, good, b, 2, 1);
					set_trade_byte(cx.gs, b, good, a, 2, 1);
					let is_strategic = scenario::resource(cx.gs, good).is_strategic() as u8 != 0;
					let kind = if is_strategic {
						item_strategic
					} else {
						item_luxury
					};
					Player::cancel_pact(cx, b as i32, a as i32, kind, good, true);
				}
			}
		}
		for k in 0..=cx.gs.city_list.last {
			if let Some(city) = find_city(&cx.gs.city_list, k) {
				City::recompute_happiness(cx.gs, city);
			}
		}
		let tell = |gs: &GameState| {
			!quiet && gs.scenario.map.unknown_210 == 0 && !(is_multiplayer(gs) as u8 != 0)
		};
		let city_name = |gs: &GameState, k: i32| {
			let city =
				find_city(&gs.city_list, k).expect("a city the resources were found joined to");
			gs.cities[city].name.view().to_vec()
		};
		if new_luxury {
			cx.gs.players[screen].flags |= told_luxury;
			if tell(cx.gs) {
				let mut popup = Popup::new(cx, PopupKind::shared);
				let name = scenario::resource(cx.gs, luxury).name.view().to_vec();
				text_param(cx, 0, &name);
				let name = city_name(cx.gs, luxury_city);
				text_param(cx, 1, &name);
				show(cx, &mut popup, str_have_luxury.get());
				popup.release(cx);
			}
		}
		if !new_strategic {
			return;
		}
		cx.gs.players[screen].flags |= told_strategic;
		if !tell(cx.gs) {
			return;
		}
		let mut popup = Popup::new(cx, PopupKind::shared);
		let name = scenario::resource(cx.gs, strategic).name.view().to_vec();
		text_param(cx, 0, &name);
		let name = city_name(cx.gs, strategic_city);
		text_param(cx, 1, &name);
		for t in 0..cx.gs.scenario.unit_type_count {
			for r in 0..3 {
				if scenario::unit_type(cx.gs, t).required_resources[r] != strategic {
					continue;
				}
				let city = find_city(&cx.gs.city_list, strategic_city)
					.expect("the city told of the resource");
				if !City::can_build_unit(cx.gs, city, t, true, 0, 0) {
					continue;
				}
				let name = scenario::unit_type(cx.gs, t).name.view().to_vec();
				text_param(cx, 2, &name);
				show(cx, &mut popup, str_have_resource.get());
				popup.release(cx);
				return;
			}
		}
		show(cx, &mut popup, str_have_resource_no_unit.get());
		popup.release(cx);
	}

	/// The resource `good` that the player's city `city` reaches: each of
	/// the player's cities joined to it has it; and where the player's
	/// capital is joined to it, a copy given to the first other player in the
	/// game that the player trades it to and that has a trade route to it,
	/// else kept for the player's own use, or counted spare where it has one.
	pub fn connect_resource(gs: &mut GameState, good: i32, player: i32, city: i32) {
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
			if trade_byte(gs, player as u32, good, q, 2) != 0
				|| trade_byte(gs, player as u32, good, q, 1) != 0
			{
				continue;
			}
			if !Player::trade_route_to(gs, player, q as i32, true) {
				continue;
			}
			given = true;
			set_trade_byte(gs, player as u32, good, q, 2, 1);
			set_trade_byte(gs, q, good, player as u32, 2, 1);
		}
		if given {
			return;
		}
		if trade_byte(gs, player as u32, good, player as u32, 0) == 0 {
			set_trade_byte(gs, player as u32, good, player as u32, 0, 1);
			set_trade_byte(gs, player as u32, good, player as u32, 1, 1);
		} else {
			if let Some(spare) = spare_resource(gs, player as u32, good) {
				*spare = spare.wrapping_add(1);
			}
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
	let mut dy_storage = 0;
	let mut dx_storage = 0;
	crate::map::map::neighbor_offset(d, &mut dx_storage, &mut dy_storage);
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
		n3_unset,
		n1,
		n5_unset,
		n5,
		n7,
	}
	if !n[1] && !n[5] {
		return false;
	}
	let (f1, f3, f7) = (n[1], n[3], n[7]);
	let mut at = if !f3 {
		if !f7 {
			return false;
		}
		if f1 { At::n1 } else { At::n3_unset }
	} else if !f7 {
		if f1 {
			At::n1
		} else {
			if n[8] {
				return false;
			}
			At::n3_unset
		}
	} else if f1 {
		At::n1
	} else {
		At::n3_unset
	};
	loop {
		at = match at {
			At::n3_unset => {
				if f3 {
					At::n5
				} else if n[2] {
					return false;
				} else {
					At::n5_unset
				}
			}
			At::n1 => {
				if f3 {
					At::n5
				} else {
					At::n5_unset
				}
			}
			At::n5_unset => {
				if n[5] {
					return true;
				}
				if n[4] {
					return false;
				}
				At::n7
			}
			At::n5 => {
				if n[5] {
					return true;
				}
				At::n7
			}
			At::n7 => {
				if f7 {
					return true;
				}
				return !n[6];
			}
		};
	}
}

/// A player's three bytes of unknown_1614 for a resource and another player
/// (or itself): whether it uses a copy it has (0), whether it has one of
/// its own to give (1), and whether that copy is spoken for (2) [guess: how
/// the three are read elsewhere]. A player's arrays exist whenever the
/// scenario has resources (Player::allocate_arrays), which is when the
/// trades' loops run, but for a player a corrupt save puts in the game
/// without starting it, whose bytes read 0 and are written nowhere.
fn trade_byte(gs: &GameState, player: u32, good: i32, other: u32, k: u32) -> u8 {
	let at = ((good as u32 * 32 + other) * 3 + k) as i32;
	array_at(&gs.players[player as usize].unknown_1614, at).unwrap_or(0)
}

fn set_trade_byte(gs: &mut GameState, player: u32, good: i32, other: u32, k: u32, value: u8) {
	let at = ((good as u32 * 32 + other) * 3 + k) as i32;
	if let Some(byte) = array_at_mut(&mut gs.players[player as usize].unknown_1614, at) {
		*byte = value;
	}
}

fn spare_resource(gs: &mut GameState, player: u32, good: i32) -> Option<&mut u8> {
	array_at_mut(&mut gs.players[player as usize].spare_resources, good)
}

/// A deal's items of a strategic and a luxury resource, which a trade that
/// can no longer be kept cancels.
const item_strategic: i32 = 5;
const item_luxury: i32 = 6;
/// The player's flags that it has been told of its first luxury and its
/// first strategic resource.
const told_luxury: u32 = 0x40;
const told_strategic: u32 = 0x20;

fn in_game(gs: &GameState, p: u32) -> bool {
	gs.game.player_bits & 1u32 << (gs.players[p as usize].id as u32 & 31) != 0
}

fn tradable(gs: &GameState, good: i32) -> bool {
	scenario::resource(gs, good).is_tradable() as u8 != 0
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
	*connection(&gs.trade_net, cf.id, ct.id) as u32 & bits != 0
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
			|| *connection(&gs.trade_net, cf.id, ct.id) as u32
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
	let flags = if is_multiplayer(cx.gs) as u8 != 0 {
		Popup::not_now
	} else {
		0
	};
	popup.text(cx, key, -1, None, flags);
	popup.show(cx);
}

#[cfg(test)]
mod tests {
	use super::*;

	/// Expected `ring_joined` results for all 256 neighbour masks, with bit
	/// `d - 1` of the index representing direction `d`.
	const ring_joined_table: &[u8; 256] = b"\
		0000010100000101000011110000111100000000000000000000111100001111\
		0101010100000101110111111101111101010101000001011101111111011111\
		0000010100000101000001010000010100000000000000000000010100000101\
		0101010100000101110111111101111101010101000001011101111111011111";

	#[test]
	fn ring_joined_as_the_original_branches() {
		for m in 0..256u32 {
			let mut n = [false; 9];
			for d in 1..9 {
				n[d] = m >> (d - 1) & 1 != 0;
			}
			assert_eq!(
				ring_joined(&n),
				ring_joined_table[m as usize] == b'1',
				"neighbours {m:#010b}"
			);
		}
	}

	#[test]
	fn a_new_net_has_no_arrays() {
		let net = TradeNet::new();
		assert_eq!(net.vtable, vtable!(trade_net_vtable));
		assert!(net.kept_steps.is_none() && net.steps.is_none() && net.per_tile.is_none());
		let finder = PathFinder::new();
		assert_eq!(finder.vtable, vtable!(path_finder_vtable));
	}
}
