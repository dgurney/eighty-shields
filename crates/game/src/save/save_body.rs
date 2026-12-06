//! The save's body (`save`): the records of a saved game written one after
//! another, or read back, the objects of the lists by id made anew as they
//! are read; and what a load calls once they are: the trade network built
//! again, the screens' kept state reset, and the tutorial's texts let go
//! of.
//!
//! The records, in their order: the scenario's, the game's (GAME), the
//! console's (CNSL), from minor 9 the map's world (WRLD with the tiles'),
//! the 32 players' (LEAD), before minor 9 the map's world, the units, the
//! cities and the colonies, the 0x100 bytes of saved_search_folder
//! (followed by 8 bytes that a load skips before minor 4), the 32 palaces
//! (PALV), the history, the tutorial (TUTR), FAXX, the replay, from minor 1
//! the network game's queue (NETQ) and object, then the airbases, the
//! victory locations, the radar towers and the outposts. A write draws
//! rand() once, for the GAME record's save_nonce, before the GAME record.
//!
//! Only save_game (which sets the format to the current one, 0x18.0x0a) and
//! load_game (which refuses majors below 0x0e) call it, and nothing else
//! sets save_major but the new game's start (0x00593f00, to 0x18): so the
//! original's paths for majors below 8 (save 7's compatibility, the default
//! rules loaded instead of the scenario's record, and its debug string),
//! and its checks for majors above 3, 9 and 0xb before the tutorial's read
//! and the FAXX and replay records, which every major it can see passes,
//! are left out. Its debug printf of the units' count (0x005f9920, an empty
//! function) is not called; its OutputDebugStringA of a player's corrupt
//! unit count is.

use civ3_base::text::cstr;
use civ3_engine::files::TextReader;
use civ3_engine::unit_art::UnitArt;

use crate::city::{City, CityRef};
use crate::engine::dataio::{self, DataIO, rest_mut};
use crate::engine::graphics::unit_art::{AnimationAt, UnitArtRules};
use crate::game::{Game, TheGame};
use crate::id_list::{IdList, ListItem, deferred_deletions_flush, delete_object};
use crate::map::map_life::{
	airfield_construct, colony_construct, outpost_construct, radar_tower_construct,
	victory_location_construct,
};
use crate::map::territory::has_radius;
use crate::map::{TheMap, TileRef};
use crate::net::mp_object::TheMpObject;
use crate::net::multiplayer::is_multiplayer;
use crate::net::net_queue::TheNetQueue;
use crate::palace::{Palace, PalaceAt};
use crate::player::{Player, PlayerAt};
use crate::replay::TheReplay;
use crate::scenario::{Scenario, TheScenario};
use crate::score::History;
use crate::source_literals::str_building_trade_network;
use crate::state::{Cx, GameState};
use crate::tile::{MapBuilding, MapBuildingRef};
use crate::trade_net::TradeNet;
use crate::tutorial::{TheTutorial, Tutorial};
use crate::unit::{Unit, UnitRef};

mod source_literals {
	civ3_base::string!(pub str_fixing_corrupt_save = b"[::game_data()]: Fixing corrupt saved game...\n");
	civ3_base::string!(pub str_variables = b"VARIABLES");
}

// What the network object's dword at 0x20 loses at a load, down to 0
// [guess: a count of turns].
const mp_load_rewind: u32 = 5;
// The bytes of saved_search_folder, and those a load skips after them in a
// save before minor 4.
const scenario_bytes: u32 = 0x100;
const old_scenario_slack: u32 = 8;
const first_minor_without_slack: i32 = 4;
// The minors from which a save holds the map's world before the players,
// and the network game's records; before minor 1 a unit's `state` of 11
// and more is of an older numbering, three less [guess: three states
// added].
const first_minor_with_early_world: i32 = 9;
const first_minor_with_network: i32 = 1;
const first_minor_with_new_states: i32 = 1;
const first_moved_state: i32 = 11;
const moved_states_by: i32 = 3;
// The ids a list by id can hold: its slots, 8 bytes each, past which the
// heap gives no block (0xffffffe0 bytes).
const most_list_ids: i32 = (0xffff_ffe0u32 / 8) as i32;
// The ids of cities: the trade network's rows and columns, by city id.
const most_city_ids: i32 = 512;
// A tile's place in the map's pixels: its x * 64, y * 32, as the halves of
// x * 128 and y * 64 the original computes.
const pixels_x_shift: u32 = 7;
const pixels_y_shift: u32 = 6;

/// A list emptied as the original inlines id_list_clear(0): its free list
/// and last cleared, then where it has slots each one freed and its object,
/// if any, deleted through its item (the item's scalar deleting
/// destructor), the slot cleared after the deletion.
fn clear<H: ListItem>(cx: &mut Cx<'_>, list: fn(&mut GameState) -> &mut IdList<H>) {
	let l = list(cx.gs);
	l.free_head = -1;
	l.free_count = 0;
	l.last = -1;
	if l.slots.is_none() {
		return;
	}
	let mut i = 0;
	while i < list(cx.gs).capacity {
		let l = list(cx.gs);
		let slot = &mut l.slots.as_mut().expect("a list's slots")[i as usize];
		slot.next_free = -1;
		if let Some(item) = slot.item {
			delete_object(cx, item.deferred());
		}
		list(cx.gs).slots.as_mut().expect("a list's slots")[i as usize].item = None;
		i += 1;
	}
}

/// What the records go through: the buffer, the bytes done, and the way.
struct Records<'a> {
	at: &'a mut [u8],
	write: bool,
	total: u32,
}

impl Records<'_> {
	/// The buffer from the records done on: none past its end, where a
	/// record's size or a save cut short runs past the file's view.
	fn here(&mut self) -> &mut [u8] {
		rest_mut(self.at, self.total)
	}

	/// A record's bytes added, false where it failed (0).
	fn add(&mut self, n: u32) -> bool {
		self.total += n;
		n != 0
	}

	/// DataIO's serialize(write, bytes) of a static object.
	fn serialize(&mut self, cx: &mut Cx<'_>, record: &mut dyn DataIO) -> bool {
		let write = self.write;
		let n = record.serialize_record(cx, write, self.here());
		self.add(n)
	}

	/// The message log's progress bar, a step of a load's.
	fn progress(&self, cx: &mut Cx<'_>) {
		if !self.write {
			cx.ui.progress(cx.gs, cx.es, 1, b"");
		}
	}

	/// Each object of a list by id written (its vtable's write), by its
	/// slots in turn as far as its last, which each write could change.
	fn write_list<H: DataIO + ListItem>(
		&mut self,
		cx: &mut Cx<'_>,
		list: fn(&mut GameState) -> &mut IdList<H>,
	) -> bool {
		let mut id = 0;
		while id <= list(cx.gs).last {
			if let Some(mut object) = list(cx.gs).object(id) {
				let n = object.write(cx, self.here());
				if !self.add(n) {
					return false;
				}
			}
			id += 1;
		}
		true
	}

	/// `count` objects read into a list: each one made by `make` in its
	/// arena, read (its vtable's read) and put in the list at the id its
	/// record gives, below `ids`, where `in_range` finds the fields that the
	/// rules index by (its owner and place, a city's culture level, queue
	/// and its citizens' city) in range; `each` then sees it. The count is
	/// the game's field, read again for each.
	#[allow(clippy::too_many_arguments)]
	fn read_list<H: DataIO + ListItem>(
		&mut self,
		cx: &mut Cx<'_>,
		list: fn(&mut GameState) -> &mut IdList<H>,
		ids: i32,
		count: fn(&GameState) -> i32,
		make: impl Fn(&mut Cx<'_>) -> H,
		id_of: fn(&GameState, H) -> i32,
		in_range: fn(&GameState, H) -> bool,
		mut each: impl FnMut(&mut Cx<'_>, H),
	) -> bool {
		let mut i = 0;
		while i < count(cx.gs) {
			let mut object = make(cx);
			let n = object.read(cx, self.here());
			if !self.add(n) {
				return false;
			}
			let id = id_of(cx.gs, object);
			// An id that no list holds, below 0 or past the slots the heap
			// gives, or a city's past the trade network's, fails the load,
			// where the original's put indexes past the list's slots or the
			// network past its rows.
			if !(0..ids).contains(&id) {
				return false;
			}
			// An owner past the 32 players, an object off the map, a city's
			// culture level past the borders' radii or queue past its nine,
			// or a city whose citizens name another fails it too, where the
			// original reads and writes past the players and their arrays,
			// the map's tiles and the path search's steps, the radii or the
			// queue, or through the null city.
			if !in_range(cx.gs, object) {
				return false;
			}
			// The list and the deferred deletion's are both the state's.
			let mut deferred = std::mem::take(&mut cx.gs.deferred_deletions);
			list(cx.gs).put(&mut deferred, id, object);
			cx.gs.deferred_deletions = deferred;
			each(cx, object);
			i += 1;
		}
		self.progress(cx);
		true
	}
}

/// Whether a map building is on the map.
fn building_placed(gs: &GameState, building: MapBuildingRef) -> bool {
	let b = &gs.map_buildings[building];
	gs.scenario
		.map
		.in_bounds(i32::from(b.x()), i32::from(b.y()))
}

/// Whether a colony, airbase, radar tower or outpost is on the map and its
/// owner (its low byte) one of the players; a victory location's word is
/// its holder.
fn building_in_range(gs: &GameState, building: MapBuildingRef) -> bool {
	building_placed(gs, building) && u32::from(gs.map_buildings[building].owner()) < Player::count
}

/// GAME's save_nonce from rand(): its remainder by 1024 as the original's
/// signed modulo leaves it, of which the low word is kept.
fn nonce(r: u32) -> i32 {
	(r as i32 % 1024) & 0xffff
}

/// A player's unit count, which a corrupt save leaves below 0, given to the
/// game's count and cleared, with the debug string.
fn fix_unit_count(gs: &mut GameState, player: u32) {
	let p = &mut gs.players[player as usize];
	if p.unit_count >= 0 {
		return;
	}
	civ3_core::process::debug_output(source_literals::str_fixing_corrupt_save.get());
	let n = p.unit_count;
	p.unit_count = 0;
	gs.game.unit_count += if n < 0 {
		0u32.wrapping_sub(n as u32) as i32
	} else {
		n
	};
}

/// A unit just read: on its tile's chain, its animation's art loaded, its
/// animation placed on its tile where it has holds_art set, and its state
/// moved to the current numbering in an older save.
fn place_unit(cx: &mut Cx<'_>, u: UnitRef, selected: &mut Option<UnitRef>) {
	// The tile's index as map_tile_at computes it; the original asks
	// map_tile for it twice, once for get_unit and once for the field.
	let map = &cx.gs.scenario.map;
	let half_width = (map.width >> 1) as u32;
	let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
	let index = (half_width.wrapping_mul(y as u32) + (((x as u32) & 0xffff) >> 1)) & 0xffff;
	let tile: TileRef = map.tile(cx.gs, index as i32);
	Unit::enter(cx.gs, u, tile);
	// The reader has refused an owner past the players.
	let owner = cx.gs.units[u].owner;
	let era = cx.gs.players[owner as usize].era;
	let mut path = *cx.es.temp_str;
	Scenario::animation_path(cx, u, era, path.data_mut(), owner);
	*cx.es.temp_str = path;
	let unit_owner = cx.gs.units[u].owner;
	UnitArt::load_animation(
		cx,
		path.view(),
		AnimationAt::unit(u),
		unit_owner,
		0xffff_ffff,
		1,
		true,
	);
	let unit = &mut cx.gs.units[u];
	if unit.animation.holds_art != 0 {
		let (x, y) = (unit.x, unit.y);
		let a = &mut unit.animation;
		a.tile_y = y;
		a.tile_x = x;
		a.set_position(
			((x as u32) << pixels_x_shift) as i32 / 2,
			((y as u32) << pixels_y_shift) as i32 / 2,
		);
		a.hold_position();
		a.object = Some(civ3_engine::animation::AnimationObject::of(u));
	}
	if cx.gs.save_minor < first_minor_with_new_states && unit.state >= first_moved_state {
		unit.state += moved_states_by;
	}
	if unit.selected != 0 {
		*selected = Some(u);
	}
}

/// The units emptied before the load's: the animator's, the unit list's
/// and the tiles' chains (whose slots the original takes as there).
fn empty_units(cx: &mut Cx<'_>) {
	cx.ui.reset_animations(cx.gs);
	clear(cx, |gs| &mut gs.unit_list.0);
	let chains = &mut cx.gs.tile_units;
	chains.free_head = -1;
	chains.free_count = 0;
	chains.last = -1;
	for i in 0..chains.capacity {
		let slot = &mut chains.slots.as_mut().expect("the tiles' chains' slots")[i as usize];
		slot.next = -1;
		slot.unit = 0;
	}
	deferred_deletions_flush(cx);
	cx.ui.select_unit(cx.gs, cx.es, None, 0);
}

/// A map building of the class its constructor makes, in the map
/// buildings' arena.
fn made(cx: &mut Cx<'_>, construct: fn(&mut GameState, MapBuildingRef)) -> MapBuildingRef {
	let building = cx.gs.map_buildings.insert(MapBuilding::default());
	construct(cx.gs, building);
	building
}

/// serialize_game_data(at, write): the game's records written at `at`, a save's
/// after its header, or read from there, a load's; the bytes they take, or 0
/// where one failed (what was read before it stays). A load makes the units,
/// cities and the other objects of the lists by id anew and sets the game up
/// around them.
pub fn serialize_game_data(cx: &mut Cx<'_>, at: &mut [u8], write: bool) -> u32 {
	let mut r = Records {
		at,
		write,
		total: 0,
	};
	if !write {
		deferred_deletions_flush(cx);
	}
	if !r.serialize(cx, &mut TheScenario) {
		return 0;
	}
	if write {
		cx.gs.game.save_nonce = nonce(cx.es.rand.rand());
	} else {
		r.progress(cx);
	}
	if !r.serialize(cx, &mut TheGame) {
		return 0;
	}
	// A last player past the players, which the loops over the players
	// count to, fails the load, where the original reads and writes past
	// the players; so does a difficulty past the DIFF records, whose
	// factors the rules divide by.
	if !write
		&& (!(-1..Player::count as i32).contains(&cx.gs.game.last_player)
			|| !(0..cx.gs.scenario.difficulty_count).contains(&cx.gs.game.difficulty))
	{
		return 0;
	}
	r.progress(cx);
	let mut console = cx.ui.console_record();
	if !r.serialize(cx, console.as_mut()) {
		return 0;
	}
	r.progress(cx);
	if cx.gs.save_minor >= first_minor_with_early_world {
		if !r.serialize(cx, &mut TheMap) {
			return 0;
		}
		r.progress(cx);
	}
	for i in 0..Player::count {
		if !r.serialize(cx, &mut PlayerAt(i as i32)) {
			return 0;
		}
		// So does a player's id past them, by which the rules index the
		// players' arrays.
		if !write && !(0..Player::count as i32).contains(&cx.gs.players[i as usize].id) {
			return 0;
		}
		fix_unit_count(cx.gs, i);
	}
	r.progress(cx);
	if cx.gs.save_minor < first_minor_with_early_world {
		if !r.serialize(cx, &mut TheMap) {
			return 0;
		}
		r.progress(cx);
	}
	let mut selected: Option<UnitRef> = None;
	if write {
		if !r.write_list(cx, |gs| &mut gs.unit_list.0)
			|| !r.write_list(cx, |gs| &mut gs.city_list.0)
			|| !r.write_list(cx, |gs| &mut gs.colony_list.0)
		{
			return 0;
		}
	} else {
		// The units' list is emptied with the animator's and the tiles'
		// chains.
		empty_units(cx);
		if !r.read_list(
			cx,
			|gs| &mut gs.unit_list.0,
			most_list_ids,
			|gs| gs.game.unit_count,
			|cx| {
				let unit = cx.gs.units.insert(Unit::default());
				let made = Unit::new(cx.es, unit);
				cx.gs.units[unit] = made;
				unit
			},
			|gs, unit| gs.units[unit].id,
			|gs, unit| {
				let u = &gs.units[unit];
				(0..Player::count as i32).contains(&u.owner) && gs.scenario.map.in_bounds(u.x, u.y)
			},
			|cx, unit| place_unit(cx, unit, &mut selected),
		) {
			return 0;
		}
		clear(cx, |gs| &mut gs.city_list.0);
		if !r.read_list(
			cx,
			|gs| &mut gs.city_list.0,
			most_city_ids,
			|gs| gs.game.city_count,
			|cx| {
				let city = cx.gs.cities.insert(City::default());
				let made = City::new(cx.gs, cx.es, city);
				cx.gs.cities[city] = made;
				city
			},
			|gs, city: CityRef| gs.cities[city].id,
			|gs, city: CityRef| {
				let c = &gs.cities[city];
				let citizens = &c.citizens;
				// Each of its citizens names it as its city, by which the
				// rules find a citizen's owner.
				let own_citizens = (0..=citizens.last)
					.filter_map(|k| citizens.object(k))
					.all(|z| gs.citizens[z].city_id == c.id);
				u32::from(c.owner) < Player::count
					&& gs.scenario.map.in_bounds(i32::from(c.x), i32::from(c.y))
					&& has_radius(c.culture_level)
					&& (0..=c.queue.len() as i32).contains(&c.queue_count)
					&& own_citizens
			},
			|_, _| {},
		) {
			return 0;
		}
		clear(cx, |gs| &mut gs.colony_list.0);
		if !r.read_list(
			cx,
			|gs| &mut gs.colony_list.0,
			most_list_ids,
			|gs| gs.game.colony_count,
			|cx| made(cx, colony_construct),
			|gs, building| gs.map_buildings[building].id,
			building_in_range,
			|_, _| {},
		) {
			return 0;
		}
	}
	{
		// As many of the bytes as the buffer has: a save cut short leaves
		// the rest of the folder as it was, where the original reads on past
		// the file's view.
		let here = r.here();
		let n = (scenario_bytes as usize).min(here.len());
		if write {
			here[..n].copy_from_slice(&cx.gs.saved_search_folder.data()[..n]);
		} else {
			cx.gs.saved_search_folder.data_mut()[..n].copy_from_slice(&here[..n]);
		}
		r.total += scenario_bytes;
		if !write {
			r.progress(cx);
			if cx.gs.save_minor < first_minor_without_slack {
				r.total += old_scenario_slack;
			}
			r.progress(cx);
		}
	}
	for i in 0..Palace::count {
		if !write {
			cx.gs.palaces[i as usize].reset();
		}
		let mut record = PalaceAt(i as i32);
		let n = if write {
			dataio::write(&mut record, cx, r.here())
		} else {
			dataio::read(&mut record, cx, r.here())
		};
		if !r.add(n) {
			return 0;
		}
	}
	if write {
		let n = History::write(cx.gs, r.here()) as i32 as u32;
		if !r.add(n) {
			return 0;
		}
		let n = dataio::write(&mut TheTutorial, cx, r.here());
		if !r.add(n) {
			return 0;
		}
	} else {
		cx.ui.reset_palace_view();
		r.progress(cx);
		cx.gs.history.clear();
		let n = History::read(cx.gs, r.here()) as i32 as u32;
		if !r.add(n) {
			return 0;
		}
		r.progress(cx);
		if !is_multiplayer(cx.gs) && cx.gs.tutorial.on != 0 {
			cx.gs.tutorial.unload();
		}
		let n = dataio::read(&mut TheTutorial, cx, r.here());
		if !r.add(n) {
			return 0;
		}
		if !is_multiplayer(cx.gs) && cx.gs.tutorial.on != 0 {
			Tutorial::set_on(cx, false);
			Tutorial::load(cx);
		}
		r.progress(cx);
	}
	let mut foreign = cx.ui.foreign_advisor_record();
	if !r.serialize(cx, foreign.as_mut()) {
		return 0;
	}
	r.progress(cx);
	if !r.serialize(cx, &mut TheReplay) {
		return 0;
	}
	r.progress(cx);
	let network = cx.gs.save_minor >= first_minor_with_network;
	if network {
		let n = TheNetQueue.serialize_record(cx, write, r.here());
		if !r.add(n) {
			return 0;
		}
	}
	r.progress(cx);
	if network {
		let n = TheMpObject.serialize_record(cx, write, r.here());
		if n == 0 {
			return 0;
		}
		if !write {
			let rewound = &mut cx.gs.mp_object.step;
			let v = (*rewound as u32).wrapping_sub(mp_load_rewind) as i32;
			*rewound = if v < 0 { 0 } else { v };
		}
		r.add(n);
	}
	if write {
		return if r.write_list(cx, |gs| &mut gs.airbase_list.0)
			&& r.write_list(cx, |gs| &mut gs.victory_location_list.0)
			&& r.write_list(cx, |gs| &mut gs.radar_tower_list.0)
			&& r.write_list(cx, |gs| &mut gs.outpost_list.0)
		{
			r.total
		} else {
			0
		};
	}
	r.progress(cx);
	let id_of = |gs: &GameState, building: MapBuildingRef| gs.map_buildings[building].id;
	clear(cx, |gs| &mut gs.airbase_list.0);
	if !r.read_list(
		cx,
		|gs| &mut gs.airbase_list.0,
		most_list_ids,
		|gs| gs.game.airbase_count,
		|cx| made(cx, airfield_construct),
		id_of,
		building_in_range,
		|_, _| {},
	) {
		return 0;
	}
	clear(cx, |gs| &mut gs.victory_location_list.0);
	if !r.read_list(
		cx,
		|gs| &mut gs.victory_location_list.0,
		most_list_ids,
		|gs| gs.game.victory_location_count,
		|cx| made(cx, victory_location_construct),
		id_of,
		building_placed,
		|_, _| {},
	) {
		return 0;
	}
	clear(cx, |gs| &mut gs.radar_tower_list.0);
	if !r.read_list(
		cx,
		|gs| &mut gs.radar_tower_list.0,
		most_list_ids,
		|gs| gs.game.radar_tower_count,
		|cx| made(cx, radar_tower_construct),
		id_of,
		building_in_range,
		|_, _| {},
	) {
		return 0;
	}
	clear(cx, |gs| &mut gs.outpost_list.0);
	if !r.read_list(
		cx,
		|gs| &mut gs.outpost_list.0,
		most_list_ids,
		|gs| gs.game.outpost_count,
		|cx| made(cx, outpost_construct),
		id_of,
		building_in_range,
		|_, _| {},
	) {
		return 0;
	}
	if !cx.ui.turns_started() {
		cx.ui.start_turns(cx.gs, cx.es);
	}
	rebuild_trade_network(cx);
	cx.ui.reset_screens(cx.gs, cx.es);
	r.progress(cx);
	if cx.gs.game.flags & Game::keep_random_state == 0 {
		cx.gs.game.random.state = civ3_core::timer::milliseconds();
	}
	if let Some(selected) = selected {
		cx.ui.select_unit(cx.gs, cx.es, Some(selected), 0);
	}
	r.total
}

/// After a load's records (0x005d2150, a method of the map that reads none of
/// it): each player's automatic improvements and trade connections computed
/// again, the barbarians' (player 0) not, then the network's resources.
pub fn rebuild_trade_network(cx: &mut Cx<'_>) {
	civ3_core::process::debug_output(str_building_trade_network.get());
	let in_game = |gs: &GameState, p: u32| {
		let id = gs.players[p as usize].id;
		gs.game.player_bits & (1u32 << ((id as u32) & 31)) != 0
	};
	// Players 1 to 31: the barbarians have no network.
	for i in 1..Player::count {
		if in_game(cx.gs, i) {
			Player::recompute_auto_improvements(cx.gs, i as i32);
		}
	}
	for i in 1..Player::count {
		if in_game(cx.gs, i) {
			TradeNet::recompute_player_connections(cx, i as i32, false, false, -1);
		}
	}
	TradeNet::recompute_resources(cx, true);
}

impl Tutorial {
	/// Where it runs: its texts freed (none after) and it stopped, as
	/// set_on(false) does; nothing where it does not.
	pub fn unload(&mut self) {
		if self.on == 0 {
			return;
		}
		for text in self.texts.iter_mut() {
			*text = None;
		}
		self.on = 0;
	}

	/// (0x005b0b50) Its texts loaded where it does not run yet: the four lines
	/// after text\tutorial.txt's #VARIABLES (as the scenario's folders resolve
	/// the name), each in a block of its own, and it running; 1 where the file
	/// or the key is missing, which leaves it as it was, else 0.
	pub fn load(cx: &mut Cx<'_>) -> u32 {
		let mut reader = TextReader::new();
		if cx.gs.tutorial.on != 0 {
			reader.destruct();
			return 0;
		}
		reader.init(0x104);
		let name = cx.gs.tutorial_file.get();
		let path = Scenario::resolve(cx, name, true).to_vec();
		if reader.open(
			cx.es,
			Some(&path),
			Some(source_literals::str_variables.get()),
		) {
			reader.destruct();
			return 1;
		}
		for k in 0..4 {
			// A line past the file's end (read_line's null) is an empty
			// text, where the original's strlen reads through null.
			let line = cstr::view(reader.read_line().unwrap_or_default()).to_vec();
			cx.gs.tutorial.texts[k] = Some(line);
		}
		reader.close();
		cx.gs.tutorial.on = 1;
		reader.destruct();
		0
	}

	/// It started (its texts loaded, load's result) where it does not
	/// run yet, or stopped (unload), as the preferences' check box and the
	/// game's start and load ask (0x005b0b00); 0 but for the load.
	pub fn set_on(cx: &mut Cx<'_>, on: bool) -> u32 {
		if on {
			return if cx.gs.tutorial.on != 0 {
				0
			} else {
				Tutorial::load(cx)
			};
		}
		cx.gs.tutorial.unload();
		0
	}
}
