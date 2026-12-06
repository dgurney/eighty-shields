//! A scenario's map at a new game: its start locations, then what its records
//! place once the game starts, and the tiles revealed.
//!
//! The start locations and what is placed draw on the game's own generator
//! (Game::random), in the original's order. The records are the scenario's
//! own, read again where the original reads them again. The debug strings
//! that the original sends to OutputDebugStringA are still sent; its debug
//! printf, an empty function, is not called.
//!
//! The records come from the scenario's file as it is: a record whose owner
//! names no player slot or civilization, a unit's type below -1, a city's
//! building past the scenario's, a camp's tribe past the game's 76, or a
//! colony's place past the map's tiles, places nothing of what it names.

use civ3_base::FixedString;
use civ3_window::input;

use crate::biq::civilization::Civilization;
use crate::biq::map_objects::StartLocation;
use crate::city::City;
use crate::map::{Map, Tile, TileRef};
use crate::net::multiplayer::is_multiplayer;
use crate::player::Player;
use crate::replay::Replay;
use crate::scenario::Scenario;
use crate::state::{Cx, GameState, find_city, player, player_mut, scenario};
use crate::trade_net::TradeNet;

civ3_base::string!(str_place_victory_point = b"\tPlace victory point location...\n");
civ3_base::string!(str_placing_cities = b"Placing cities...\n");
civ3_base::string!(str_placing_colonies = b"Placing colonies...\n");
civ3_base::string!(str_placing_units = b"Placing units...\n");
civ3_base::string!(str_setting_up_tile_objects = b"Setting up tile objects...\n");

// The records' owner_type: the barbarians', a civilization's, a player's,
// and for start locations anyone's.
const owner_anyone: i32 = 0;
const owner_barbarians: i32 = 1;
const owner_civilization: i32 = 2;
const owner_player: i32 = 3;
/// A player's civilization that the setup leaves to the start locations.
const any_civilization: i32 = -2;
// The BLDG characteristics of a great and a small wonder, and the flags of a
// building that no city is given and of one a city is given as its
// production instead.
const great_wonder: u32 = 1 << 2;
const small_wonder: u32 = 1 << 3;
const not_given: u32 = 1 << 0;
const given_as_production: u32 = 1 << 19;
/// The overlays that a scenario's colony, airfield, radar tower or outpost
/// clears first.
const colony_overlays: u32 = Tile::airfield | Tile::radar | Tile::outpost;
/// The camps' tribe where a camp has none.
const no_tribe: i32 = 0x4b;
/// The replay's entry of the scenario's things placed.
const replay_scenario_placed: u8 = 0xf;
const player_count_max: i32 = Player::count as i32;

/// The slot of a player's record's owner: the LEAD record's index, one past
/// the barbarians, as the original's `owner >= 0 ? owner + 1: owner`.
fn slot_of(owner: i32) -> i32 {
	if owner >= 0 { owner + 1 } else { owner }
}

/// Whether the player in a slot is in the game: its id's bit of the game's
/// players (a shift by the id's low five bits). A slot outside the players,
/// which the original reads past them for, holds none.
fn live(gs: &GameState, slot: i32) -> bool {
	if !(0..player_count_max).contains(&slot) {
		return false;
	}
	let id = player(gs, slot as u32).id as u32;
	gs.game.player_bits & 1u32 << (id & 31) != 0
}

/// A RACE record by its index: none past the scenario's, which the original
/// reads past its records for.
fn civilization_at(gs: &GameState, index: i32) -> Option<&Civilization> {
	gs.scenario
		.civilizations
		.as_ref()?
		.get(usize::try_from(index).ok()?)
}

fn race_player(gs: &GameState, civ: &Civilization) -> i32 {
	civ.player(gs)
}

fn race_in_play(gs: &GameState, civ: &Civilization) -> bool {
	civ.in_play(gs) != 0
}

fn log_step(cx: &mut Cx<'_>) {
	cx.ui.progress(cx.gs, cx.es, 1, &[]);
}

fn debug(text: &[u8]) {
	civ3_core::process::debug_output(text);
}

/// The busy cursor over a step, and the progress dialog of `steps` started
/// where no busy cursor was up; as the original inlines it.
struct BusyCursor {
	saved: u32,
	started: bool,
}

impl BusyCursor {
	fn new(cx: &mut Cx<'_>, steps: u32) -> Self {
		let saved = input::cursor();
		input::set_cursor(input::cursor::WAIT);
		let started = !cx.ui.busy();
		if started {
			cx.ui.progress_begin(cx.gs, cx.es, steps);
		}
		BusyCursor { saved, started }
	}

	fn end(&self, cx: &mut Cx<'_>) {
		if self.started {
			cx.ui.end_busy(cx.gs, cx.es);
		}
		input::set_cursor(self.saved);
	}
}

/// An array of `count` indices, and a shuffle of them on the game's
/// generator: each in turn swapped with one drawn of the count, which is
/// read again at each.
fn new_order(count: i32) -> Vec<i32> {
	(0..count.max(0)).collect()
}

fn shuffle(gs: &mut GameState, order: &mut [i32], count: i32) {
	for i in 0..count {
		let j = gs.game.random.draw(count as u32) & 0xffff;
		if j == i {
			continue;
		}
		order.swap(i as usize, j as usize);
	}
}

/// The tile at a scenario record's place, by the low words of its
/// coordinates: the dummy tile where the index is past the map's tiles,
/// which the original reads past its table for.
fn record_tile(gs: &GameState, x: i32, y: i32) -> TileRef {
	let map = &gs.scenario.map;
	map.tile(
		gs,
		map.tile_index((x as u32 & 0xffff) as i32, (y as u32 & 0xffff) as i32),
	)
}

impl Player {
	/// 0x0055f990: the tribe's byte of the game's at 0x70 set (none for a
	/// tribe past the 76 there, which the original writes past them for); the
	/// units are of the scenario's basic barbarian type, read for each.
	pub fn place_camp_units(cx: &mut Cx<'_>, player: i32, tribe: i32, x: i32, y: i32) {
		if let Some(in_use) = cx
			.gs
			.game
			.barbarian_tribes_in_use
			.get_mut(tribe as u32 as usize)
		{
			*in_use = 1;
		}
		for _ in 0..2 {
			let r#type = cx.gs.scenario.rules.basic_barbarian;
			let unit = Player::spawn_unit(cx, player, r#type, x, y, tribe, -1, 0, 0, -1);
			if let Some(unit) = unit {
				cx.gs.units[unit].experience = 0;
			}
		}
	}
}

impl Map {
	/// 0x005d1840
	pub fn set_up_scenario(cx: &mut Cx<'_>, player_count: i32, player_civs: &mut [i32]) {
		let cursor = BusyCursor::new(cx, 0xf);
		cx.gs.scenario.map.finalize_settings();
		Map::progress(cx);
		Map::alloc_resource_counts(cx.gs);
		Map::progress(cx);
		Map::place_scenario_start_locations(cx, player_count, player_civs);
		Map::mark_chokepoints(cx);
		Map::progress(cx);
		for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
			let p = cx.gs.scenario.map.tile_coords(i, "map_set_up_scenario");
			Map::refresh_tile(
				cx.gs,
				(p.x as u32 & 0xffff) as i32,
				(p.y as u32 & 0xffff) as i32,
			);
		}
		Map::progress(cx);
		cx.ui.redraw_screen();
		let landmasses = cx.gs.scenario.map.continent_count() as u32;
		cx.gs.game.resize_continents(landmasses as i32);
		Map::progress(cx);
		TradeNet::set_up(cx.gs);
		Map::progress(cx);
		cursor.end(cx);
	}

	/// 0x005d1980. Three passes over the records in the shuffled order, each
	/// while fewer than `player_count` and the records' count are placed; a
	/// record placed, or whose slot or civilization is taken, is not looked at
	/// again. The player's own records (kind 3) take its slot, owner + 1 (an
	/// owner of -1 or less, which the original reads below the 32 slots for,
	/// finds its slot taken); a civilization's (2) the first free slot of a
	/// player of that civilization; then anyone's (0), or a civilization's
	/// not yet placed for a player of any civilization (-2), who becomes of
	/// that one, the first free slot. A civilization past the scenario's is
	/// one already placed.
	pub fn place_scenario_start_locations(
		cx: &mut Cx<'_>,
		player_count: i32,
		player_civs: &mut [i32],
	) {
		if cx.gs.scenario.start_location_count == 0 {
			Scenario::start_locations_from_tiles(cx.gs);
		}
		Map::progress(cx);
		let gs = &mut *cx.gs;
		let count = gs.scenario.start_location_count;
		let civilizations = gs.scenario.civilization_count;
		let mut civ_used = vec![0u8; civilizations.max(0) as usize];
		let mut used = vec![0u8; count.max(0) as usize];
		let mut order = new_order(count);
		for k in 0..32 {
			gs.scenario.map.start_locations[k] = -1;
		}
		Map::progress(cx);
		shuffle(cx.gs, &mut order, count);
		Map::progress(cx);

		let gs = &mut *cx.gs;
		let record = |gs: &GameState, i: i32| -> StartLocation {
			scenario::record(&gs.scenario.start_locations, order[i as usize]).clone()
		};
		let index_of = |gs: &GameState, r: &StartLocation| {
			let map = &gs.scenario.map;
			let index = (map.width >> 1) as u32 * r.y as u32 + ((r.x as u32 & 0xffff) >> 1);
			(index & 0xffff) as i32
		};
		let civ_is_used = |civ_used: &[u8], civ: i32| {
			usize::try_from(civ)
				.ok()
				.and_then(|c| civ_used.get(c))
				.is_none_or(|&u| u != 0)
		};
		let mark_civ = |civ_used: &mut [u8], civ: i32| {
			if let Some(u) = usize::try_from(civ).ok().and_then(|c| civ_used.get_mut(c)) {
				*u = 1;
			}
		};
		let slot_free = |gs: &GameState, slot: i32| {
			(0..32).contains(&slot) && gs.scenario.map.start_locations[slot as usize] == -1
		};
		let mut placed = 0;

		let mut i = 0;
		while i < count && placed < player_count && placed < count {
			let at = order[i as usize] as usize;
			if used[at] != 0 {
				i += 1;
				continue;
			}
			let r = record(gs, i);
			if r.owner_type != owner_player || r.owner >= player_count {
				i += 1;
				continue;
			}
			let slot = slot_of(r.owner);
			if slot_free(gs, slot) {
				gs.scenario.map.start_locations[slot as usize] = index_of(gs, &r);
				placed += 1;
				let civ = player_civs[r.owner as usize];
				if civ > -1 {
					mark_civ(&mut civ_used, civ);
				}
			}
			used[at] = 1;
			i += 1;
		}
		Map::progress(cx);

		let gs = &mut *cx.gs;
		let mut i = 0;
		while i < count && placed < player_count && placed < count {
			let at = order[i as usize] as usize;
			i += 1;
			if used[at] != 0 {
				continue;
			}
			let r = record(gs, i - 1);
			if r.owner_type != owner_civilization {
				continue;
			}
			if civ_is_used(&civ_used, r.owner) {
				used[at] = 1;
				continue;
			}
			for p in 0..player_count {
				if slot_free(gs, slot_of(p)) && player_civs[p as usize] == r.owner {
					gs.scenario.map.start_locations[slot_of(p) as usize] = index_of(gs, &r);
					placed += 1;
					mark_civ(&mut civ_used, player_civs[p as usize]);
					used[at] = 1;
				}
				if used[at] != 0 {
					break;
				}
			}
		}
		Map::progress(cx);

		let gs = &mut *cx.gs;
		let mut i = 0;
		while i < count && placed < player_count && placed < count {
			let at = order[i as usize] as usize;
			i += 1;
			if used[at] != 0 {
				continue;
			}
			for p in 0..player_count {
				if slot_free(gs, slot_of(p)) {
					let r = record(gs, i - 1);
					if r.owner_type == owner_anyone
						|| (player_civs[p as usize] == any_civilization
							&& !civ_is_used(&civ_used, r.owner))
					{
						gs.scenario.map.start_locations[slot_of(p) as usize] = index_of(gs, &r);
						placed += 1;
						used[at] = 1;
						if r.owner_type == owner_civilization {
							player_civs[p as usize] = r.owner;
						}
						if player_civs[p as usize] > -1 {
							mark_civ(&mut civ_used, player_civs[p as usize]);
						}
					}
				}
				if used[at] != 0 {
					break;
				}
			}
		}
		Map::progress(cx);

		Map::progress(cx);
		if placed < player_count {
			let seed = cx.gs.game.random.draw(0xffff) & 0xffff;
			Map::place_start_locations(cx, false, seed, -1, false, 0);
		}
		Map::progress(cx);
	}

	/// 0x005d1ea0
	pub fn place_scenario_things(cx: &mut Cx<'_>) {
		cx.gs.scenario.map.unknown_210 = 1;
		let cursor = BusyCursor::new(cx, 8);
		cx.es.temp_str.data_mut()[0] = 0;
		let label = crate::state::labels::get(cx.gs, cx.es, crate::labels::configuring_scenario)
			.unwrap_or(&[])
			.to_vec();
		cx.es.temp_str.assign(&label);
		let text = cx.es.temp_str.view().to_vec();
		cx.ui.progress(cx.gs, cx.es, 0, &text);
		Map::place_scenario_camps(cx);
		log_step(cx);
		if cx.gs.scenario.colony_count != 0 {
			debug(str_placing_colonies.get());
			Map::place_scenario_colonies(cx);
		}
		log_step(cx);
		if cx.gs.scenario.city_count != 0 {
			debug(str_placing_cities.get());
			Map::place_scenario_cities(cx);
		}
		log_step(cx);
		if cx.gs.scenario.unit_count != 0 {
			debug(str_placing_units.get());
			Map::place_scenario_units(cx);
		}
		log_step(cx);
		let s = &mut cx.gs.scenario;
		s.resize_start_locations(0);
		s.resize_cities(0);
		s.resize_units(0);
		s.resize_colonies(0);
		log_step(cx);
		debug(crate::source_literals::str_building_trade_network.get());
		// The players but the barbarians.
		for k in 1..player_count_max {
			if live(cx.gs, k) {
				Player::recompute_auto_improvements(cx.gs, k);
			}
		}
		for k in 1..player_count_max {
			if live(cx.gs, k) {
				TradeNet::recompute_player_connections(cx, k, false, false, -1);
			}
		}
		TradeNet::recompute_resources(cx, true);
		log_step(cx);
		let mut i = 0;
		while i <= cx.gs.city_list.last {
			if let Some(city) = find_city(cx.gs, i) {
				City::ai_set_production(cx, city, 1);
			}
			i += 1;
		}
		log_step(cx);
		cursor.end(cx);
		cx.gs.scenario.map.unknown_210 = 0;
	}

	/// 0x005d21e0. A camp's tile tells its tribe (get_barbarian_tribe's word)
	/// and the victory point its victory location's id
	/// (get_victory_location's); a victory location of the list with that id
	/// at the tile's place, by the words of its x and y, leaves it alone, else
	/// the tile's id is cleared and a new victory location made on the game's
	/// map.
	pub fn place_scenario_camps(cx: &mut Cx<'_>) {
		debug(str_setting_up_tile_objects.get());
		for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
			let t = cx.gs.scenario.map.tile_unchecked(i);
			if cx.gs.tiles[t].has_camp(0) != 0 {
				if cx.gs.tiles[t].get_barbarian_tribe() as i16 == -1 {
					cx.gs.tiles[t].set_barbarian_tribe(no_tribe as i16);
				}
				let p = cx
					.gs
					.scenario
					.map
					.tile_coords(i, "map_place_scenario_camps");
				let tribe = i32::from(cx.gs.tiles[t].get_barbarian_tribe() as i16);
				Player::place_camp_units(
					cx,
					0,
					tribe,
					(p.x as u32 & 0xffff) as i32,
					(p.y as u32 & 0xffff) as i32,
				);
			}
			if cx.gs.tiles[t].has_victory_location() == 0 {
				continue;
			}
			let p = cx
				.gs
				.scenario
				.map
				.tile_coords(i, "map_place_scenario_camps");
			let (x, y) = ((p.x as u32 & 0xffff) as i32, (p.y as u32 & 0xffff) as i32);
			let id = i32::from(cx.gs.tiles[t].get_victory_location());
			if let Some(there) = cx.gs.victory_location_list.object(id) {
				let b = &cx.gs.map_buildings[there];
				if i32::from(b.x()) == x && i32::from(b.y()) == y {
					continue;
				}
			}
			cx.gs.tiles[t].set_victory_location(-1);
			Map::add_victory_location(cx.gs, x, y, -1);
			debug(str_place_victory_point.get());
		}
	}

	/// 0x005d2370
	pub fn place_scenario_colonies(cx: &mut Cx<'_>) {
		let count = cx.gs.scenario.colony_count;
		let mut order = new_order(count);
		shuffle(cx.gs, &mut order, count);
		for k in 0..count {
			let at = order[k as usize];
			let r = scenario::record(&cx.gs.scenario.colonies, at);
			let (owner_type, owner) = (r.owner_type, r.owner);
			if owner_type == owner_civilization {
				let Some(civ) = civilization_at(cx.gs, owner) else {
					continue;
				};
				let player = race_player(cx.gs, civ);
				if race_in_play(cx.gs, civ) {
					Map::place_scenario_colony(cx, player, at);
				}
			} else if owner_type == owner_player {
				let slot = slot_of(owner);
				if live(cx.gs, slot) {
					Map::place_scenario_colony(cx, slot, at);
				}
			}
		}
	}

	/// 0x005d24b0: the scenario's CLNY record at `record`.
	pub fn place_scenario_colony(cx: &mut Cx<'_>, player: i32, record: i32) {
		let r = scenario::record(&cx.gs.scenario.colonies, record);
		let (x, y, improvement) = (r.x, r.y, r.improvement);
		let t = record_tile(cx.gs, x, y);
		Tile::clear_flags(cx, t, Tile::overlays as i32, colony_overlays, -1, -1);
		match improvement as u32 {
			0 => {
				Player::add_colony(cx, player, x, y, -1, false);
			}
			1 => {
				Player::add_airbase(cx, player, x, y, -1, false);
			}
			2 => Player::add_radar_tower(cx, player, x, y, -1),
			3 => Player::add_outpost(cx, player, x, y, -1),
			_ => {}
		}
	}

	/// 0x005d25f0. The cities' buildings: each great or small wonder, and
	/// each building that BLDG's flag 0 marks (one no city is given by its own
	/// record), goes to the cities whose records have it, in an order drawn
	/// anew for each, the civilizations' cities first for a wonder and the
	/// players' first for the others, a great wonder until it is built and a
	/// small one but where its player has it already.
	pub fn place_scenario_cities(cx: &mut Cx<'_>) {
		let count = cx.gs.scenario.city_count;
		for automatic in [false, true] {
			for k in 0..count {
				let r = scenario::record(&cx.gs.scenario.cities, k);
				if (r.use_auto_name != 0) != automatic {
					continue;
				}
				let (owner_type, owner) = (r.owner_type, r.owner);
				if owner_type == owner_civilization {
					let civ = owner;
					let Some(record) = civilization_at(cx.gs, civ) else {
						continue;
					};
					let player = race_player(cx.gs, record);
					if race_in_play(cx.gs, record) {
						Map::place_scenario_city(cx, player, civ, k);
					}
				} else if owner_type == owner_player {
					let slot = slot_of(owner);
					if live(cx.gs, slot) {
						let race = player(cx.gs, slot as u32).race;
						Map::place_scenario_city(cx, slot, race, k);
					}
				}
			}
		}
		Replay::add(cx.gs, replay_scenario_placed, 0, 0, 0, None, 0);

		let mut order = new_order(count);
		for b in 0..cx.gs.scenario.building_count {
			let (characteristics, flags) = {
				let building = scenario::building(cx.gs, b);
				(building.characteristics, building.flags)
			};
			let wonder = characteristics & (great_wonder | small_wonder) != 0;
			if !wonder && flags & not_given == 0 {
				continue;
			}
			shuffle(cx.gs, &mut order, count);
			for e in 0..count + count {
				if characteristics & great_wonder != 0 && cx.gs.game.wonder_built(b) != 0 {
					break;
				}
				let first_round = e < count;
				let at = order[(if first_round { e } else { e - count }) as usize];
				let r = scenario::record(&cx.gs.scenario.cities, at);
				let wanted = if first_round == wonder {
					owner_civilization
				} else {
					owner_player
				};
				if r.owner_type != wanted {
					continue;
				}
				let owner = if r.owner_type == owner_civilization {
					civilization_at(cx.gs, r.owner).map(|civ| race_player(cx.gs, civ))
				} else {
					Some(slot_of(r.owner))
				};
				if !r.has_building(b) {
					continue;
				}
				let Some(city) = crate::map::map::city_at(cx.gs, r.x, r.y) else {
					continue;
				};
				if characteristics & small_wonder != 0 {
					// A record's player that is none of the players has the
					// wonder, as far as this placing goes.
					let has_it = match owner.filter(|p| (0..player_count_max).contains(p)) {
						Some(p) => {
							let cities = player(cx.gs, p as u32)
								.small_wonder_cities
								.as_ref()
								.expect("the player's small wonders");
							cities[b as usize] != -1
						}
						None => true,
					};
					if has_it {
						continue;
					}
				}
				City::add_or_remove_improvement(cx, city, b, 1, 1);
			}
		}

		log_step(cx);
		for k in 0..count {
			let r = scenario::record(&cx.gs.scenario.cities, k);
			let Some(city) = crate::map::map::city_at(cx.gs, r.x, r.y) else {
				continue;
			};
			City::recompute_cultural_level(cx, city, false, true, true);
			let c = &cx.gs.cities[city];
			let (x, y, level) = (i32::from(c.x), i32::from(c.y), c.culture_level);
			cx.ui.refresh_map(cx.gs, cx.es, x, y, level);
		}
		log_step(cx);
		Map::recompute_borders(cx);
		for k in 0..count {
			let r = scenario::record(&cx.gs.scenario.cities, k);
			let Some(city) = crate::map::map::city_at(cx.gs, r.x, r.y) else {
				continue;
			};
			City::assign_citizens(cx.gs, city, 1);
			let c = &cx.gs.cities[city];
			let (x, y, level) = (i32::from(c.x), i32::from(c.y), c.culture_level);
			cx.ui.refresh_map(cx.gs, cx.es, x, y, level);
		}
		Replay::add(cx.gs, replay_scenario_placed, 0, 0, 0, None, 0);
	}

	/// 0x005d2b20: the scenario's CITY record at `record`. The name, for a
	/// record named automatically, is the player's next. The city's culture
	/// for its owner is the record's, at least 0, and the player's total gains
	/// it, at least 0 after.
	pub fn place_scenario_city(cx: &mut Cx<'_>, player: i32, civ: i32, record: i32) {
		let mut name = FixedString::<0x18>::new();
		let r = scenario::record(&cx.gs.scenario.cities, record).clone();
		if r.use_auto_name != 0 {
			Player::name_next_city(cx, player, name.data_mut(), None);
		}
		let chosen = if r.use_auto_name != 0 {
			name.view().to_vec()
		} else {
			r.name.view().to_vec()
		};
		let Some(city) = Player::create_city(cx, player, r.x, r.y, civ, -1, &chosen, false) else {
			return;
		};
		if is_multiplayer(cx.gs) {
			let id = cx.gs.cities[city].id;
			cx.ui.send_city(cx.gs, cx.es, id, 0);
		}
		if r.size > 1 {
			City::add_population(cx.gs, city, r.size - 1, -1);
		}
		let culture = r.culture;
		let c = &mut cx.gs.cities[city];
		c.culture[usize::from(c.owner)] = if culture > 0 { culture } else { 0 };
		let total = &mut player_mut(cx.gs, player as u32).culture.total;
		*total += r.culture;
		if *total < 0 {
			*total = 0;
		}
		for i in 0..r.building_count {
			let b = r.buildings.as_ref().expect("the city record's buildings")[i as usize];
			if b == -1 {
				continue;
			}
			// A building past the scenario's is none of its buildings.
			if !(0..cx.gs.scenario.building_count).contains(&b) {
				continue;
			}
			let building = scenario::building(cx.gs, b);
			if building.characteristics & (great_wonder | small_wonder) != 0 {
				continue;
			}
			let flags = building.flags;
			if flags & not_given != 0 {
				continue;
			}
			if flags & given_as_production != 0 {
				City::set_production(cx, city, 1, b, 0);
			} else {
				City::add_or_remove_improvement(cx, city, b, 1, 1);
			}
		}
		City::ai_set_production(cx, city, 1);
	}

	/// 0x005d2cc0
	pub fn place_scenario_units(cx: &mut Cx<'_>) {
		let count = cx.gs.scenario.unit_count;
		let mut order = new_order(count);
		shuffle(cx.gs, &mut order, count);
		for k in 0..count {
			let at = order[k as usize];
			let r = scenario::record(&cx.gs.scenario.units, at);
			let (owner_type, owner) = (r.owner_type, r.owner);
			if owner_type == owner_barbarians {
				let in_play = civilization_at(cx.gs, 0).is_some_and(|civ| race_in_play(cx.gs, civ));
				if live(cx.gs, 0) && in_play {
					Map::place_scenario_unit(cx, 0, at);
				}
			} else if owner_type == owner_civilization {
				let Some(civ) = civilization_at(cx.gs, owner) else {
					continue;
				};
				let player = race_player(cx.gs, civ);
				if race_in_play(cx.gs, civ) {
					Map::place_scenario_unit(cx, player, at);
				}
			} else if owner_type == owner_player {
				let slot = slot_of(owner);
				if live(cx.gs, slot) {
					Map::place_scenario_unit(cx, slot, at);
				}
			}
		}
	}

	/// 0x005d2e40: the scenario's UNIT record at `record`. The type: the
	/// record's (its civilization's king for use_civ_king, written to the
	/// record), none for -1 or below (none of the PRTO records). Without a
	/// strategy, a draw among the type and the PRTO records from it on that
	/// are a strategy of it (base_type), the type itself for 0, the n-th of
	/// those for n; with one, the type where it has that strategy's bit (a
	/// shift by its low five bits), else the first of those records with the
	/// bit; none where none is.
	pub fn place_scenario_unit(cx: &mut Cx<'_>, player: i32, record: i32) {
		let use_civ_king = scenario::record(&cx.gs.scenario.units, record).use_civ_king;
		if use_civ_king != 0 {
			let race = crate::state::player(cx.gs, player as u32).race;
			let king = scenario::civilization(cx.gs, race).king_unit;
			let units = cx.gs.scenario.units.as_mut().expect("the scenario's units");
			units[record as u32 as usize].unit_type = king;
		}
		let r = scenario::record(&cx.gs.scenario.units, record).clone();
		let base = r.unit_type;
		if base < 0 {
			return;
		}
		let s = &cx.gs.scenario;
		let type_at = |t: i32| scenario::unit_type(cx.gs, t);
		let mut r#type = base;
		if r.ai_strategy == -1 {
			let mut choices = 1;
			for t in base..s.unit_type_count {
				if type_at(t).base_type == base {
					choices += 1;
				}
			}
			let mut n = cx.gs.game.random.draw(choices as u32) & 0xffff;
			let kind = r.unit_type;
			r#type = kind;
			if n != 0 {
				n -= 1;
				let s = &cx.gs.scenario;
				while r#type < s.unit_type_count {
					if scenario::unit_type(cx.gs, r#type).base_type == kind {
						if n == 0 {
							break;
						}
						n -= 1;
					}
					r#type += 1;
				}
			}
		} else {
			let bit = 1u32 << (r.ai_strategy as u32 & 31);
			if r#type < s.unit_type_count && type_at(r#type).ai_strategies & bit == 0 {
				while r#type < s.unit_type_count
					&& !(type_at(r#type).base_type == base
						&& type_at(r#type).ai_strategies & bit != 0)
				{
					r#type += 1;
				}
			}
		}
		if r#type >= cx.gs.scenario.unit_type_count {
			return;
		}
		let tribe = if r.owner_type == owner_barbarians {
			r.owner
		} else {
			-1
		};
		let Some(unit) = Player::spawn_unit(cx, player, r#type, r.x, r.y, tribe, -1, 0, 0, -1)
		else {
			return;
		};
		let u = &mut cx.gs.units[unit];
		if !r.custom_name.view().is_empty() {
			u.name.assign(r.custom_name.view());
		}
		u.experience = r.experience;
	}

	/// 0x005d3030. The shift by the player's id is by its low five bits; the
	/// map's tile at an index outside it is the dummy tile.
	pub fn reveal(cx: &mut Cx<'_>, all: bool) {
		for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
			let t = cx.gs.scenario.map.tile(cx.gs, i);
			if !all && cx.gs.tiles[t].has_feature_15() == 0 {
				continue;
			}
			let p = cx.gs.scenario.map.tile_coords(i, "map_reveal");
			for k in 0..player_count_max {
				if live(cx.gs, k) {
					Player::reveal_tile(
						cx,
						k,
						(p.x as u32 & 0xffff) as i32,
						(p.y as u32 & 0xffff) as i32,
					);
				}
			}
		}
		cx.ui.redraw_all_tiles(cx.gs, cx.es);
	}
}

impl Scenario {
	/// 0x0059a020. The new record, reset once, is given anyone's owner and
	/// the tile's place for each tile with a start's feature; the old records
	/// are destroyed and freed as the resizes do. The tiles are the game's
	/// map's, unchecked.
	pub fn start_locations_from_tiles(gs: &mut GameState) {
		let mut r = StartLocation::new();
		gs.scenario.start_locations = None;
		gs.scenario.start_location_count = 0;
		for i in 0..i32::from(gs.scenario.map.tile_count) {
			let map = &gs.scenario.map;
			let t = map.tiles.as_ref().expect("the map's tiles")[i as usize];
			if gs.tiles[t].has_feature_19() == 0 {
				continue;
			}
			r.owner_type = 0;
			r.owner = 0;
			let p = map.tile_coords(i, "scenario_start_locations_from_tiles");
			r.x = (p.x as u32 & 0xffff) as i32;
			r.y = (p.y as u32 & 0xffff) as i32;
			gs.scenario.add_start_location(&r);
		}
	}
}
