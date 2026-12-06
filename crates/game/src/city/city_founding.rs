//! The founding of a city: a unit's founding, a player's new city (C3X's
//! Leader_create_city) and its set-up, the name of a player's next city, a
//! city's grace from the culture flip and its governor's settings.
//!
//! neighbor_offset's offsets and the set-up's local of the new citizen's
//! index (which the timers' resize also takes as its zero) are locals here,
//! as they are in the original's frame.

use civ3_base::crt::strings::{same_ignoring_case, starts_ignoring_case};
use civ3_base::literals::source::str_space;
use civ3_base::string;
use civ3_base::x86::{bit, checked_div, checked_rem};

use crate::biq::building::Building;
use crate::city::city::timers_fit;
use crate::city::{Citizen, City, CityRef, entry_at, knows_job_tech};
use crate::game::{Game, clamp_int};
use crate::interface::{Popup, PopupKind};
use crate::labels;
use crate::map::map::{city_at, neighbor_offset};
use crate::map::{Map, Tile, wrap_coord};
use crate::net::multiplayer::is_multiplayer;
use crate::player::Player;
use crate::replay::Replay;
use crate::state::game::player_is_human;
use crate::state::{Cx, GameState, find_city, find_unit, map, player, scenario};
use crate::tile::MapBuilding;
use crate::trade_net::TradeNet;
use crate::unit::{Unit, UnitRef};

string!(str_istanbul = b"Istanbul");
string!(str_mingapulco = b"Mingapulco");
string!(str_neo = b"Neo-");
string!(str_not_constantinople = b"Not Constantinople");
string!(str_tenochtitlan = b"Tenochtitlan");
string!(str_tokyo = b"Tokyo");
string!(str_toomanycities = b"TOOMANYCITIES");

const none: u32 = 0xFFFF_FFFF;
// The cities a game holds at most (C3X's ADDR_CITY_LIM_CMP_IN_CREATE_CITY).
const most_cities: i32 = 0x200;
// The debug bit of seeing everything and those a network game clears
// (Game::debug_bits).
const see_everything: u32 = 8;
const network_cleared: u32 = 0xc;
// The animation of a founding (Animation::Kind) [guess: its name].
const kind_found: i32 = 0xc;
// The overlays a new city's tile loses (Tile::overlays): the mine, the
// irrigation, the fortress and the pollution; the features' bit of the
// tiles of a city's area (Tile::Flags' 2) [guess: what it means]; the roads
// it gets: the road, and the railroad with its worker job's tech.
const cleared_overlays: u32 = 0x5c;
const area_feature: u32 = 0x20000;
const road: u32 = 1;
const road_and_railroad: u32 = 3;
const overlays: i32 = 0;
const features: i32 = 2;
const railroad_job: i32 = 4;
// The tiles of a city's area (neighbor_offset's first 21), and those whose
// cities a new city's grace reaches (the first 77).
const area_tiles: i32 = 21;
const flip_tiles: i32 = 77;
// An owner that is no player's (they are 0 to 31).
const no_player: u8 = 0xff;
// The grace of a new city, its cultural level (City::culture_level), its
// production queue's largest count and the size up to which it gets its
// citizen.
const new_city_grace: i32 = 10;
const new_city_culture_level: i32 = 1;
const queue_most: i32 = 9;
const citizens_most: i32 = 0xff;
// The game's flags of the flag games (capture the flag, return it), and of
// those that give a new city of the AI's a defender beyond the second
// difficulty [guess: which modes].
const flag_games: u32 = 0x24000;
const defended_games: u32 = 0x25c00;
const defended_difficulty: i32 = 2;
// The best_defender arguments of a defensive unit type [guess].
const defensive_0: u32 = 0;
const defensive_1: u32 = 1;
// The replay's kinds of a new city.
const replay_city_0: u8 = 0;
const replay_city: u8 = 1;
// The map view's flag of a refresh [guess].
const map_view_refresh_bit: u32 = 2;
// The variants a new city draws, distinct, of 8, and of them those it
// copies.
const variant_count: usize = 6;
const variants_copied: usize = 4;
const variant_kinds: i32 = 8;
// The city names' length.
const name_size: usize = 24;

/// The n-th tile around (x, y), by neighbor_offset's offsets at dx and dy,
/// through the map's wrap_x and wrap_y.
fn around(gs: &GameState, dx: &mut i32, dy: &mut i32, n: i32, x: i32, y: i32) -> (i32, i32) {
	let m = &gs.scenario.map;
	neighbor_offset(n, dx, dy);
	(m.wrap_x(x + *dx), m.wrap_y(y + *dy))
}

/// Whether (x, y) is on the main screen.
fn on_screen(cx: &Cx<'_>, x: i32, y: i32) -> bool {
	cx.ui.tile_on_screen(cx.gs, x, y, 0, 0)
}

/// Whether the screen player sees all, the bits a network game clears
/// cleared first.
fn sees_everything(gs: &mut GameState) -> bool {
	if is_multiplayer(gs) {
		gs.game.debug_bits &= !network_cleared;
	}
	gs.game.debug_bits & see_everything == see_everything
}

/// lstrcpynA's: at most n - 1 bytes, a byte at a time, and a NUL after
/// them.
fn lstrcpyn(to: &mut [u8], from: &[u8], n: usize) {
	let mut i = 0;
	while i + 1 < n && i < from.len() && from[i] != 0 {
		to[i] = from[i];
		i += 1;
	}
	to[i] = 0;
}

fn difficulty(gs: &GameState) -> &crate::biq::difficulty::Difficulty {
	scenario::difficulty(gs, gs.game.difficulty)
}

fn spawn(cx: &mut Cx<'_>, p: i32, r#type: i32, x: i32, y: i32) {
	Player::spawn_unit(
		cx,
		p,
		r#type,
		x,
		y,
		none as i32,
		none as i32,
		0,
		0,
		none as i32,
	);
}

impl Unit {
	/// Its founding of a city at its place, named `name` (empty for its
	/// owner's next name), at `id` (-1 for any): shown where the screen
	/// player sees it, a war with the territory's owner where it may bring
	/// one, its owner's new city, which it leaves the game for; for none, the
	/// message of too many cities to its owner on the screen.
	pub fn found_city(cx: &mut Cx<'_>, unit: UnitRef, name: &[u8], id: i32) -> Option<CityRef> {
		let mut popup = Popup::new(cx, PopupKind::shared);
		let city = found_city(cx, &mut popup, unit, name, id);
		popup.release(cx);
		city
	}
}

/// The body of Unit::found_city, with the game's popup.
fn found_city(
	cx: &mut Cx<'_>,
	popup: &mut Popup,
	u: UnitRef,
	name: &[u8],
	id: i32,
) -> Option<CityRef> {
	let viewer = cx.ui.screen_player();
	let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
	if Game::has_debug_bit(cx.gs, see_everything)
		|| Player::sees_tile(cx.gs, viewer, ux, uy)
		|| Unit::owner_on_military_map_of(cx.gs, u, viewer)
	{
		cx.ui.show_tile(cx.gs, cx.es, ux, uy);
		if cx.gs.units[u].animation.holds_art != 0 && !is_multiplayer(cx.gs) {
			cx.ui.set_animating(true);
			cx.gs.units[u].unknown_1dc = 1;
			cx.ui.play_unit(cx.gs, cx.es, u, kind_found, false);
			cx.gs.units[u].unknown_1dc = 0;
			cx.ui.set_animating(false);
		}
	}
	let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
	let territory = cx.gs.tiles[map::tile_at(cx.gs, ux, uy)].get_territory();
	Unit::may_declare_war(cx, u, i32::from(territory), true);
	let unit = &cx.gs.units[u];
	let (owner, ux, uy, race) = (unit.owner, unit.x, unit.y, unit.race);
	let Some(city) = Player::create_city(cx, owner, ux, uy, race, id, name, true) else {
		if cx.gs.units[u].owner != cx.ui.screen_player() {
			return None;
		}
		let network = if is_multiplayer(cx.gs) {
			Popup::not_now
		} else {
			0
		};
		popup.text(cx, str_toomanycities.get(), -1, None, network);
		popup.show(cx);
		return None;
	};
	// Where the screen player sees the place or has the unit's owner's
	// military map, the unit's byte at 0x400 is cleared.
	let now = cx.ui.screen_player();
	let unit = &cx.gs.units[u];
	let (owner, ux, uy) = (unit.owner, unit.x, unit.y);
	if sees_everything(cx.gs)
		|| Player::sees_tile(cx.gs, now, ux, uy)
		|| player(cx.gs, now as u32).contact[owner as usize] & Player::military_map != 0
	{
		cx.gs.units[u].animation.unknown_184 = 0;
	}
	Unit::despawn(cx, u, 0, true, false, false, false, false, false);
	if !is_multiplayer(cx.gs) {
		City::ai_set_production(cx, city, 1);
	}
	Some(city)
}

impl Player {
	/// Its new city at (x, y) (C3X's Leader_create_city), at `id` in the city
	/// list or for -1 at a free slot: none past 512 cities, on a city or at
	/// an id in use; the units of others there despawned, the tile's terrain
	/// cleared of what a city clears and its improvements of what a city does
	/// not keep, the counts one more, the tile taken from the area of the
	/// city whose area it was in, and the city set up (City::set_up).
	///
	/// A landmass past the game's and the player's counts of cities by
	/// landmass is counted in none.
	pub fn create_city(
		cx: &mut Cx<'_>,
		player: i32,
		x: i32,
		y: i32,
		race: i32,
		id: i32,
		name: &[u8],
		recompute_borders: bool,
	) -> Option<CityRef> {
		let mut id = id;
		let gs = &mut *cx.gs;
		let cities = &gs.city_list;
		if cities.last - cities.free_count + 1 >= most_cities {
			return None;
		}
		let index = gs.scenario.map.tile_index(x, y);
		let here = gs.scenario.map.tile(gs, index);
		if gs.tiles[here].has_city() {
			return None;
		}
		let landmass = i32::from(gs.tiles[map::tile_at(gs, x, y)].get_landmass());

		// At an id the original inlines the city's constructor, which makes
		// the city only where the id is free.
		if id >= 0 && gs.city_list.object(id).is_some() {
			return None;
		}
		let made = gs.cities.insert(City::default());
		gs.cities[made] = City::new(gs, cx.es, made);
		let gs = &mut *cx.gs;
		let city = gs
			.city_list
			.insert(&mut gs.deferred_deletions, &mut id, || Some(made))?;
		// Until its set-up the city is no player's: the corruption of the
		// city that stops working the tile counts its owner's cities in the
		// list, where the original leaves this new city's owner unset on the
		// heap.
		gs.cities[city].owner = no_player;
		let p_id = crate::state::player(gs, player as u32).id;

		// Others' units there leave the game.
		let mut i = 0;
		while i <= cx.gs.unit_list.last {
			let at = i;
			i += 1;
			let Some(u) = find_unit(cx.gs, at) else {
				continue;
			};
			let unit = &cx.gs.units[u];
			if unit.owner == p_id || unit.x != x || unit.y != y {
				continue;
			}
			if is_multiplayer(cx.gs) {
				let uid = unit.id;
				cx.ui.despawn(cx.gs, cx.es, uid, p_id, 0, 0, 0, 1);
			} else {
				Unit::despawn(cx, u, p_id, false, false, false, true, false, false);
			}
		}

		// The terrain that a worker's job would clear goes but for a
		// landmark's, and the improvements a city does not keep.
		let gs = &mut *cx.gs;
		let here = gs.scenario.map.tile(gs, index);
		if gs.tiles[here].is_landmark() as u8 == 0 && gs.tiles[here].terrain_rule_70(gs) != -1 {
			let base = gs.tiles[here].base_terrain();
			Map::change_tile_terrain(cx, base, x, y);
		}
		let here = cx.gs.scenario.map.tile(cx.gs, index);
		Tile::clear_flags(cx, here, overlays, cleared_overlays, x, y);
		let gs = &mut *cx.gs;
		gs.game.city_count += 1;
		if let Some(n) = entry_at(&mut gs.game.per_continent, landmass) {
			*n += 1;
		}
		gs.players[player as u32 as usize].city_count += 1;
		if let Some(n) = entry_at(
			&mut gs.players[player as u32 as usize].cities_on_landmass,
			landmass,
		) {
			*n += 1;
		}

		// The city whose area the tile was in stops working it, and the tile
		// is the new city's.
		let here = gs.scenario.map.tile(gs, index);
		let area = find_city(gs, i32::from(gs.tiles[here].city_area));
		if let Some(area) = area {
			let a = &gs.cities[area];
			let n = gs
				.scenario
				.map
				.neighbor_index(i32::from(a.x), i32::from(a.y), x, y, area_tiles)
				as u32;
			City::stop_working_tile(gs, area, n as i32);
		}
		let here = gs.scenario.map.tile(gs, index);
		gs.tiles[here].set_city(id as i16);
		gs.tiles[here].city_area = id as i16;
		if let Some(area) = area {
			City::assign_citizens(gs, area, 0);
		}

		City::set_up(cx, city, id, x, y, p_id, race, name, recompute_borders);
		let viewer = cx.ui.screen_player();
		let c = &cx.gs.cities[city];
		let t = map::tile_at(cx.gs, i32::from(c.x), i32::from(c.y));
		let viewer_id = crate::state::player(cx.gs, (viewer & 0xff) as u32).id;
		if (sees_everything(cx.gs) || cx.gs.tiles[t].explored & bit(viewer_id) != 0)
			&& on_screen(cx, x, y)
		{
			cx.ui.redraw_map();
		}
		Some(city)
	}

	/// The name of its next city into `name`, 24 bytes: from its
	/// civilization's list, round after round of it with "New" and a number,
	/// or a number for a list of none, the first that no city but `city` (if
	/// any) has. An empty name is taken by any other city.
	pub fn name_next_city(cx: &mut Cx<'_>, player: i32, name: &mut [u8], city: Option<CityRef>) {
		let label = |cx: &Cx<'_>| {
			crate::state::labels::get(cx.gs, cx.es, labels::new_city)
				.unwrap_or_default()
				.to_vec()
		};
		let race = crate::state::player(cx.gs, player as u32).race;
		name[0] = 0;
		let mut n = crate::state::player(cx.gs, player as u32).next_city_name;
		let mut unique = false;
		while !unique {
			cx.es.temp_str.data_mut()[0] = 0;
			let civ = scenario::civilization(cx.gs, race);
			let count = civ.city_name_count;
			if count == 0 {
				cx.es.temp_str.append((n / 2 + 1).to_string().as_bytes());
			} else {
				let k = checked_rem(n, count, "Player::name_next_city");
				let round = checked_div(n, count, "Player::name_next_city");
				// A name before the list (a next name below 0 from an
				// edited save) is empty, which any city has, where the
				// original reads before the names.
				let listed = civ
					.city_names
					.as_deref()
					.and_then(|names| names.get(k as u32 as usize))
					.map_or_else(Vec::new, |name| name.text.view().to_vec());
				// An odd round's names are new: Neo-Tokyo, else "New" and the
				// name, but for a name that starts with it.
				if round & 1 != 0 {
					cx.es.temp_str.data_mut()[0] = 0;
					if cx.es.language == 0 && same_ignoring_case(&listed, str_tokyo.get()) {
						cx.es.temp_str.append(str_neo.get());
					} else {
						let first = label(cx);
						if !starts_ignoring_case(&first, &listed, first.len() as u32) {
							cx.es.temp_str.append(&label(cx));
							cx.es.temp_str.append(str_space.get());
						}
					}
				}
				cx.es.temp_str.append(&listed);
				if round == 1 {
					if cx.es.language == 0 {
						if same_ignoring_case(&listed, str_istanbul.get()) {
							cx.es.temp_str.data_mut()[0] = 0;
							cx.es.temp_str.append(str_not_constantinople.get());
						} else if same_ignoring_case(&listed, str_tenochtitlan.get()) {
							cx.es.temp_str.data_mut()[0] = 0;
							cx.es.temp_str.append(str_mingapulco.get());
						}
					}
				} else if round > 1 {
					cx.es.temp_str.append(str_space.get());
					cx.es
						.temp_str
						.append((round / 2 + 1).to_string().as_bytes());
				}
			}
			lstrcpyn(name, cx.es.temp_str.view(), name_size);
			unique = true;
			let given = civ3_base::text::until_nul(name);
			let mut i = 0;
			while unique && i <= cx.gs.city_list.last {
				let at = i;
				i += 1;
				let Some(other) = find_city(cx.gs, at) else {
					continue;
				};
				if Some(other) == city {
					continue;
				}
				if given.is_empty() || same_ignoring_case(cx.gs.cities[other].name.view(), given) {
					unique = false;
				}
			}
			n += 1;
		}
		let count = scenario::civilization(cx.gs, race).city_name_count;
		cx.gs.players[player as u32 as usize].next_city_name =
			checked_rem(n, count, "Player::name_next_city");
	}
}

impl City {
	/// Its founding: a new city's set-up, at its id and place, of its owner:
	/// its name (`name`, or for an empty one the owner's next), its fields,
	/// its governor and grace from the culture flip, its area's tiles marked,
	/// a first city its owner's capital with the palace (and an AI's its free
	/// units), the borders recomputed with `recompute_borders`, a citizen of
	/// `race` (the owner's for -1), a colony, airbase, radar tower or outpost
	/// off its tile, and its variants drawn.
	///
	/// neighbor_offset's offsets are in the name's argument slot and a local,
	/// for both rings of tiles; the new citizen's index, and before it the
	/// timers' zero, in the argument slot of recompute_borders.
	pub fn set_up(
		cx: &mut Cx<'_>,
		city: CityRef,
		id: i32,
		x: i32,
		y: i32,
		owner: i32,
		race: i32,
		name: &[u8],
		recompute_borders: bool,
	) {
		let mut dx = race;
		let mut local: i32;
		let mut dy = 0;
		{
			let c = &mut cx.gs.cities[city];
			c.id = id;
			c.y = y as i16;
			c.rally_x = -1;
			c.rally_y = -1;
			c.x = x as i16;
			c.owner = owner as u8;
			c.name.data_mut()[0] = 0;
		}
		if !name.is_empty() && name[0] != 0 {
			lstrcpyn(cx.gs.cities[city].name.data_mut(), name, name_size);
		} else {
			let mut next = [0u8; name_size];
			Player::name_next_city(cx, owner, &mut next, Some(city));
			cx.gs.cities[city].name.data_mut()[..name_size].copy_from_slice(&next);
		}

		cx.gs.cities[city].resources = 0;
		City::renew_citizens(cx, city);
		{
			let c = &mut cx.gs.cities[city];
			c.culture_income = 0;
			c.culture = [0; 32];
			c.propaganda_unhappy = 0;
			c.rush_unhappy_turns = 0;
			c.status = 0;
		}
		City::set_default_governor(cx.gs, city);
		let turn = cx.gs.game.turn;
		{
			let c = &mut cx.gs.cities[city];
			c.upkeep = 0;
			c.food = 0;
			c.shields = 0;
			c.pollution = 0;
			c.animation_id = 0;
			// The original leaves the order's id (City+0x4c) unset until
			// ai_set_production calls set_production(0, -1, 0): stale heap
			// bytes of -1 make set_production return early. -2 ("no order
			// yet") so nothing reads unset heap bytes and the first
			// set_production runs.
			c.order.r#type = City::nothing;
			c.order.id = -2;
			c.queue_count = clamp_int(0, 0, queue_most);
			for k in 0..queue_most as usize {
				c.queue[k].r#type = City::nothing;
			}
		}
		let mut founded = std::mem::take(&mut cx.gs.cities[city].founded);
		founded.set_turn(cx.gs, turn);
		cx.gs.cities[city].founded = founded;
		City::set_flip_grace(cx.gs, city, new_city_grace);
		{
			let c = &mut cx.gs.cities[city];
			c.culture_level = new_city_culture_level;
			c.diseased = 0;
			c.disease_kind = 0;
			c.draft_count = 0;
			c.draft_unhappy_turns = 0;
			// The original leaves teleports unset on the heap until the
			// first upkeep.
			c.teleports = 0;
		}
		let specialists = cx.gs.cities[city].population.specialists;
		City::reset_specialists(cx.gs, city, specialists, none as i32);
		{
			let c = &mut cx.gs.cities[city];
			c.improvements.bits = [0; 32];
			c.improvements_too.bits = [0; 32];
			c.yields = [0; 12];
			// add_or_remove_improvement below calls recompute_production
			// before the tiles' yields are tallied.
			c.tile_yields = [0; 3];
			c.hud_icons = [-1; 9];
			c.hud_drawn = 0;
		}
		for k in 0..area_tiles {
			let c = &cx.gs.cities[city];
			let (nx, ny) = around(cx.gs, &mut dx, &mut dy, k, i32::from(c.x), i32::from(c.y));
			if !cx.gs.scenario.map.in_bounds(nx, ny) {
				continue;
			}
			let t = map::tile_at(cx.gs, nx, ny);
			Tile::set_flags(cx, t, features, area_feature, none as i32, none as i32);
		}

		// A player's first city is its capital, with the first building that
		// is the centre of an empire, and in a flag game a flag unit owed.
		if player(cx.gs, owner as u32).city_count == 1 {
			Player::set_capital(cx, owner, Some(city));
			let mut b = 0;
			while b < cx.gs.scenario.building_count {
				if scenario::building(cx.gs, b).flags & Building::center_of_empire != 0 {
					City::add_or_remove_improvement(cx, city, b, 1, 0);
					break;
				}
				b += 1;
			}
			if cx.gs.game.flags & flag_games != 0
				&& player(cx.gs, owner as u32).victory_points[1] != 0
			{
				let flag_unit = cx.gs.scenario.rules.flag_unit;
				spawn(cx, owner, flag_unit, x, y);
			}
		}
		if recompute_borders {
			Map::recompute_borders(cx);
		}
		let level = cx.gs.cities[city].culture_level;
		cx.ui.refresh_map(cx.gs, cx.es, x, y, level);
		// The pushes at 0x004ae618–0x004ae61a use the full incoming coordinates
		// and player ID.
		let kind = if cx.gs.scenario.map.unknown_210 != 0 {
			replay_city_0
		} else {
			replay_city
		};
		let city_name = cx.gs.cities[city].name.view().to_vec();
		Replay::add(cx.gs, kind, owner, x, y, Some(&city_name), 0);

		// Its tile's roads, with the railroad where the owner knows its tech.
		let t = map::tile_at(cx.gs, x, y);
		if cx.gs.tiles[t].road_bonus(cx.gs) as u32 != 0 {
			let own = i32::from(cx.gs.cities[city].owner);
			let railroad = knows_job_tech(cx.gs, own, railroad_job);
			Tile::set_flags(
				cx,
				t,
				overlays,
				if railroad { road_and_railroad } else { road },
				x,
				y,
			);
		}
		TradeNet::add_city(cx, city);

		// The timers, one per improvement, 0: the vector grown by inserts
		// of the local's 0 at its end, or cut by an erase; none past the
		// heap's limit, as the constructor's.
		let gs = &mut *cx.gs;
		let count = gs.scenario.building_count as u32;
		let c = &mut gs.cities[city];
		c.extra_shields = 0;
		c.timer_count = count as i32;
		local = 0;
		let timers = &mut c.timer_vector;
		let size = if timers.first.is_some() {
			timers.last
		} else {
			0
		};
		if size < count {
			if timers_fit(timers, count - size) {
				timers.insert(timers.last, count - size, local);
			}
		} else if count < timers.size() {
			timers.erase(count, timers.last);
		}
		for timer in timers.items_mut().iter_mut().take(count as i32 as usize) {
			*timer = 0;
		}

		// The yields of its tile and of those of its area that are its.
		gs.cities[city].tile_yields = [0; 3];
		City::add_or_remove_tile_yield(gs, city, 0, true);
		for k in 1..area_tiles {
			let c = &gs.cities[city];
			let (nx, ny) = around(gs, &mut dx, &mut dy, k, i32::from(c.x), i32::from(c.y));
			if !gs.scenario.map.in_bounds(nx, ny) {
				continue;
			}
			if i32::from(gs.tiles[map::tile_at(gs, nx, ny)].city_area) == gs.cities[city].id {
				City::add_or_remove_tile_yield(gs, city, k, true);
			}
		}
		City::recompute_food_and_yields(gs, city);

		// Its citizen.
		if gs.cities[city].population.size < citizens_most {
			let c = &mut gs.cities[city];
			if let Some(z) = c.citizens.add(&mut gs.citizens, Some(&mut local)) {
				let nationality = if race == -1 {
					player(gs, u32::from(gs.cities[city].owner)).race
				} else {
					race
				};
				let cid = gs.cities[city].id;
				Citizen::init(gs, z, local, cid, nationality);
				let c = &mut gs.cities[city];
				let more = c.population.size + 1;
				c.population.size = if more >= i32::MAX { i32::MAX } else { more };
				City::recompute_yields_and_happiness(gs, city);
				City::assign_citizens(gs, city, 0);
			}
		}

		// An AI's first city gets the units of its difficulty, and in the
		// games that give them, a city of the AI's a defender above the
		// second.
		let defender =
			|gs: &mut GameState| City::best_defender(gs, city, defensive_0, defensive_1) as u32;
		let owner_id = player(cx.gs, owner as u32).id;
		if player(cx.gs, owner as u32).city_count == 1 && !player_is_human(cx.gs, owner_id) {
			let mut i = 0;
			while i < difficulty(cx.gs).ai_defensive_start_units {
				let t = defender(cx.gs);
				spawn(cx, owner, t as i32, x, y);
				i += 1;
			}
			let mut i = 0;
			while i < difficulty(cx.gs).ai_offensive_start_units {
				let t = City::best_attacker(cx.gs, city) as u32;
				spawn(cx, owner, t as i32, x, y);
				i += 1;
			}
			let mut i = 0;
			while i < difficulty(cx.gs).extra_start_unit_1 {
				let t = cx.gs.scenario.rules.start_unit_1;
				spawn(cx, owner, t, x, y);
				i += 1;
			}
			let mut i = 0;
			while i < difficulty(cx.gs).extra_start_unit_2 {
				let t = cx.gs.scenario.rules.start_unit_2;
				spawn(cx, owner, t, x, y);
				i += 1;
			}
		}
		let owner_id = player(cx.gs, owner as u32).id;
		if !player_is_human(cx.gs, owner_id)
			&& cx.gs.game.flags & defended_games != 0
			&& cx.gs.game.difficulty > defended_difficulty
		{
			let t = defender(cx.gs);
			spawn(cx, owner, t as i32, x, y);
		}
		City::ai_set_production(cx, city, 1);
		City::assign_citizens(cx.gs, city, 1);

		// The colony, airbase, radar tower or outpost that was there goes.
		let t = map::tile_at(cx.gs, x, y);
		if cx.gs.tiles[t].has_colony() {
			let at = cx.gs.tiles[t].get_building();
			if let Some(colony) = cx.gs.colony_list.object(i32::from(at)) {
				MapBuilding::remove_colony(cx, colony, true);
			}
		}
		let t = map::tile_at(cx.gs, x, y);
		if cx.gs.tiles[t].has_airfield(0) != 0 {
			let at = cx.gs.tiles[t].get_building();
			if let Some(airbase) = cx.gs.airbase_list.object(i32::from(at)) {
				MapBuilding::remove_airbase(cx, airbase, true);
			}
		}
		let t = map::tile_at(cx.gs, x, y);
		if cx.gs.tiles[t].has_radar(0) != 0 {
			Map::remove_radar_tower(cx, x, y);
		}
		let t = map::tile_at(cx.gs, x, y);
		if cx.gs.tiles[t].has_outpost(0) != 0 {
			Map::remove_outpost(cx, x, y);
		}
		cx.ui.refresh_map_view(map_view_refresh_bit);

		// Its variants, distinct draws of the C runtime's rand.
		let c = &mut cx.gs.cities[city];
		for k in 0..variant_count {
			c.variants[k] = -1;
			if k < variants_copied {
				c.variants_too[k] = -1;
			}
		}
		let mut drawn = 0;
		while drawn < variant_count {
			let v = (cx.es.rand.rand() as i32 % variant_kinds) & 0xffff;
			let c = &mut cx.gs.cities[city];
			if c.variants[..drawn].contains(&v) {
				continue;
			}
			c.variants[drawn] = v;
			if drawn < variants_copied {
				c.variants_too[drawn] = v;
			}
			drawn += 1;
		}
	}

	/// Its turns of grace from the culture flip, and at least as many for
	/// the cities of other players among the 76 tiles around it. dx is in the
	/// argument's slot and dy a local; the original inlines the wraps.
	pub fn set_flip_grace(gs: &mut GameState, city: CityRef, turns: i32) {
		let mut dx = turns;
		let mut dy = 0;
		gs.cities[city].flip_grace = turns;
		for k in 1..flip_tiles {
			neighbor_offset(k, &mut dx, &mut dy);
			let m = &gs.scenario.map;
			let c = &gs.cities[city];
			let x = wrap_coord(
				i32::from(c.x) + dx,
				m.width,
				m.wrap_flags & Map::wraps_x != 0,
			);
			let y = wrap_coord(
				i32::from(c.y) + dy,
				m.height,
				m.wrap_flags & Map::wraps_y != 0,
			);
			if !m.in_bounds(x, y) {
				continue;
			}
			let Some(other) = city_at(gs, x, y) else {
				continue;
			};
			if gs.cities[other].owner == gs.cities[city].owner {
				continue;
			}
			if turns > gs.cities[other].flip_grace {
				gs.cities[other].flip_grace = turns;
			}
		}
	}

	/// Its governor's settings and kinds of builds: for a person's city
	/// outside a network game, its owner's capital's with the preference,
	/// else the preferences'; else its owner's civilization's.
	pub fn set_default_governor(gs: &mut GameState, city: CityRef) {
		let owner = i32::from(gs.cities[city].owner);
		if player_is_human(gs, player(gs, owner as u32).id) && !is_multiplayer(gs) {
			if gs.game.preferences & Game::capital_governor != 0
				&& let Some(capital) = find_city(gs, player(gs, owner as u32).capital)
			{
				let k = &gs.cities[capital];
				let (governor, never, often) = (k.governor, k.build_never, k.build_often);
				let c = &mut gs.cities[city];
				c.governor = governor;
				c.build_never = never;
				c.build_often = often;
				return;
			}
			let setup = &gs.new_game;
			let (governor, never, often) =
				(setup.governor, setup.governor_never, setup.governor_often);
			let c = &mut gs.cities[city];
			c.governor = governor;
			c.build_never = never;
			c.build_often = often;
			return;
		}
		let race = |gs: &GameState| player(gs, owner as u32).race;
		let governor = scenario::civilization(gs, race(gs)).governor_settings;
		let never = scenario::civilization(gs, race(gs)).build_never;
		let often = scenario::civilization(gs, race(gs)).build_often;
		let c = &mut gs.cities[city];
		c.governor = governor;
		c.build_never = never;
		c.build_often = often;
	}
}
