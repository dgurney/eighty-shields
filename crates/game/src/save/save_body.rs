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
//! rand() once, for the GAME record's save_id, before the GAME record.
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
use crate::map::map_life::{
	airfield_construct, colony_construct, outpost_construct, radar_tower_construct,
	victory_location_construct,
};
use crate::map::{TheMap, TileRef};
use crate::net::civ3_peer::TheCiv3Peer;
use crate::net::multiplayer::is_multiplayer;
use crate::net::net_queue::TheNetQueue;
use crate::palace::{Palace, PalaceAt};
use crate::path_manager::PathManager;
use crate::player::{Leader, PlayerAt};
use crate::replay::TheReplay;
use crate::scenario::{Scenario, TheScenario};
use crate::score::Histograph;
use crate::source_literals::STR_BUILDING_TRADE_NETWORK;
use crate::state::{Cx, GameState};
use crate::tile::{MapBuilding, MapBuildingRef};
use crate::trash_array::{ListItem, TrashArray, deferred_deletions_flush, delete_object};
use crate::tutorial::{Civ3Tutorial, TheTutorial};
use crate::unit::{Unit, UnitRef};

mod source_literals {
	pub const STR_FIXING_CORRUPT_SAVE: &[u8] = b"[::game_data()]: Fixing corrupt saved game...\n";
	pub const STR_VARIABLES: &[u8] = b"VARIABLES";
}

// What the network object's dword at 0x20 loses at a load, down to 0
// [guess: a count of turns].
const MP_LOAD_REWIND: u32 = 5;
// The bytes of saved_search_folder, and those a load skips after them in a
// save before minor 4.
const SCENARIO_BYTES: u32 = 0x100;
const OLD_SCENARIO_SLACK: u32 = 8;
const FIRST_MINOR_WITHOUT_SLACK: i32 = 4;
// The minors from which a save holds the map's world before the players,
// and the network game's records; before minor 1 a unit's `state` of 11
// and more is of an older numbering, three less [guess: three states
// added].
const FIRST_MINOR_WITH_EARLY_WORLD: i32 = 9;
const FIRST_MINOR_WITH_NETWORK: i32 = 1;
const FIRST_MINOR_WITH_NEW_STATES: i32 = 1;
const FIRST_MOVED_STATE: i32 = 11;
const MOVED_STATES_BY: i32 = 3;
// The ids a list by id can hold: its slots, 8 bytes each, past which the
// heap gives no block (0xffffffe0 bytes).
const MOST_LIST_IDS: i32 = (0xffff_ffe0u32 / 8) as i32;
// A tile's place in the map's pixels: its x * 64, y * 32, as the halves of
// x * 128 and y * 64 the original computes.
const PIXELS_X_SHIFT: u32 = 7;
const PIXELS_Y_SHIFT: u32 = 6;

/// A list emptied as the original inlines id_list_clear(0): its free list
/// and last cleared, then where it has slots each one freed and its object,
/// if any, deleted through its item (the item's scalar deleting
/// destructor), the slot cleared after the deletion.
fn clear<H: ListItem>(cx: &mut Cx<'_>, list: fn(&mut GameState) -> &mut TrashArray<H>) {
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
		list: fn(&mut GameState) -> &mut TrashArray<H>,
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
	/// record gives; `each` then sees it. The count is the game's field,
	/// read again for each.
	fn read_list<H: DataIO + ListItem>(
		&mut self,
		cx: &mut Cx<'_>,
		list: fn(&mut GameState) -> &mut TrashArray<H>,
		count: fn(&GameState) -> i32,
		make: impl Fn(&mut Cx<'_>) -> H,
		id_of: fn(&GameState, H) -> i32,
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
			// gives, fails the load, where the original's put indexes past
			// the list's slots.
			if !(0..MOST_LIST_IDS).contains(&id) {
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

/// GAME's save_id from rand(): its remainder by 1024 as the original's
/// signed modulo leaves it, of which the low word is kept.
fn nonce(r: u32) -> i32 {
	(r as i32 % 1024) & 0xffff
}

/// A player's unit count, which a corrupt save leaves below 0, given to the
/// game's count and cleared, with the debug string.
fn fix_unit_count(gs: &mut GameState, player: u32) {
	let leader = &mut gs.players[player as usize];
	if leader.unit_count >= 0 {
		return;
	}
	civ3_core::process::debug_output(source_literals::STR_FIXING_CORRUPT_SAVE);
	let n = leader.unit_count;
	leader.unit_count = 0;
	gs.game.unit_count += if n < 0 {
		0u32.wrapping_sub(n as u32) as i32
	} else {
		n
	};
}

/// A unit just read: on its tile's chain, its animation's art loaded, its
/// animation placed on its tile where it has holds_art set, and its state
/// moved to the current numbering in an older save. Whether it is the
/// selected unit.
fn place_unit(cx: &mut Cx<'_>, unit_ref: UnitRef) -> bool {
	// The tile's index as map_tile_at computes it; the original asks
	// map_tile for it twice, once for unit and once for the field.
	let map = &cx.gs.scenario.map;
	let half_width = (map.width >> 1) as u32;
	let (x, y) = (cx.gs.units[unit_ref].x, cx.gs.units[unit_ref].y);
	let index = (half_width.wrapping_mul(y as u32) + (((x as u32) & 0xffff) >> 1)) & 0xffff;
	let tile: TileRef = map.tile(cx.gs, index as i32);
	Unit::enter(cx.gs, unit_ref, tile);
	let owner = cx.gs.units[unit_ref].owner;
	let era = cx.gs.players[owner as usize].era;
	let mut path = *cx.es.temp_str;
	Scenario::animation_path(cx, unit_ref, era, path.data_mut());
	*cx.es.temp_str = path;
	let unit_owner = cx.gs.units[unit_ref].owner;
	UnitArt::load_animation(
		cx,
		path.view(),
		AnimationAt::Unit(unit_ref),
		unit_owner,
		0xffff_ffff,
		1,
		true,
	);
	let unit = &mut cx.gs.units[unit_ref];
	if unit.animation.holds_art != 0 {
		let (x, y) = (unit.x, unit.y);
		let animation = &mut unit.animation;
		animation.status.tile_y = y;
		animation.status.tile_x = x;
		animation.set_current_xy(
			((x as u32) << PIXELS_X_SHIFT) as i32 / 2,
			((y as u32) << PIXELS_Y_SHIFT) as i32 / 2,
		);
		animation.reset_requested_xy();
		animation.object = Some(civ3_engine::animation::AnimationObject::of(unit_ref));
	}
	if cx.gs.save_minor < FIRST_MINOR_WITH_NEW_STATES && unit.orders >= FIRST_MOVED_STATE {
		unit.orders += MOVED_STATES_BY;
	}
	unit.selected != 0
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
	let mut records = Records {
		at,
		write,
		total: 0,
	};
	if !write {
		deferred_deletions_flush(cx);
	}
	if !records.serialize(cx, &mut TheScenario) {
		return 0;
	}
	if write {
		cx.gs.game.save_id = nonce(cx.es.rand.rand());
	} else {
		records.progress(cx);
	}
	if !records.serialize(cx, &mut TheGame) {
		return 0;
	}
	records.progress(cx);
	let mut console = cx.ui.console_record();
	if !records.serialize(cx, console.as_mut()) {
		return 0;
	}
	records.progress(cx);
	if cx.gs.save_minor >= FIRST_MINOR_WITH_EARLY_WORLD {
		if !records.serialize(cx, &mut TheMap) {
			return 0;
		}
		records.progress(cx);
	}
	for i in 0..Leader::COUNT {
		if !records.serialize(cx, &mut PlayerAt(i as i32)) {
			return 0;
		}
		fix_unit_count(cx.gs, i);
	}
	records.progress(cx);
	if cx.gs.save_minor < FIRST_MINOR_WITH_EARLY_WORLD {
		if !records.serialize(cx, &mut TheMap) {
			return 0;
		}
		records.progress(cx);
	}
	let mut selected: Option<UnitRef> = None;
	if write {
		if !records.write_list(cx, |gs| &mut gs.unit_list.0)
			|| !records.write_list(cx, |gs| &mut gs.city_list.0)
			|| !records.write_list(cx, |gs| &mut gs.colony_list.0)
		{
			return 0;
		}
	} else {
		// The units' list is emptied with the animator's and the tiles'
		// chains.
		empty_units(cx);
		if !records.read_list(
			cx,
			|gs| &mut gs.unit_list.0,
			|gs| gs.game.unit_count,
			|cx| {
				let unit = cx.gs.units.insert(Unit::default());
				let made = Unit::new(cx.es, unit);
				cx.gs.units[unit] = made;
				unit
			},
			|gs, unit| gs.units[unit].id,
			|cx, unit| {
				if place_unit(cx, unit) {
					selected = Some(unit);
				}
			},
		) {
			return 0;
		}
		clear(cx, |gs| &mut gs.city_list.0);
		if !records.read_list(
			cx,
			|gs| &mut gs.city_list.0,
			|gs| gs.game.city_count,
			|cx| {
				let city = cx.gs.cities.insert(City::default());
				let made = City::new(cx.gs, cx.es, city);
				cx.gs.cities[city] = made;
				city
			},
			|gs, city: CityRef| gs.cities[city].id,
			|_, _| {},
		) {
			return 0;
		}
		clear(cx, |gs| &mut gs.colony_list.0);
		if !records.read_list(
			cx,
			|gs| &mut gs.colony_list.0,
			|gs| gs.game.colony_count,
			|cx| made(cx, colony_construct),
			|gs, building| gs.map_buildings[building].id,
			|_, _| {},
		) {
			return 0;
		}
	}
	{
		// As many of the bytes as the buffer has: a save cut short leaves
		// the rest of the folder as it was, where the original reads on past
		// the file's view.
		let here = records.here();
		let n = (SCENARIO_BYTES as usize).min(here.len());
		if write {
			here[..n].copy_from_slice(&cx.gs.saved_search_folder.data()[..n]);
		} else {
			cx.gs.saved_search_folder.data_mut()[..n].copy_from_slice(&here[..n]);
		}
		records.total += SCENARIO_BYTES;
		if !write {
			records.progress(cx);
			if cx.gs.save_minor < FIRST_MINOR_WITHOUT_SLACK {
				records.total += OLD_SCENARIO_SLACK;
			}
			records.progress(cx);
		}
	}
	for i in 0..Palace::COUNT {
		if !write {
			cx.gs.palaces[i as usize].reset();
		}
		let mut record = PalaceAt(i as i32);
		let n = if write {
			dataio::write(&mut record, cx, records.here())
		} else {
			dataio::read(&mut record, cx, records.here())
		};
		if !records.add(n) {
			return 0;
		}
	}
	if write {
		let n = Histograph::write(cx.gs, records.here()) as i32 as u32;
		if !records.add(n) {
			return 0;
		}
		let n = dataio::write(&mut TheTutorial, cx, records.here());
		if !records.add(n) {
			return 0;
		}
	} else {
		cx.ui.reset_palace_view();
		records.progress(cx);
		cx.gs.history.clear();
		let n = Histograph::read(cx.gs, records.here()) as i32 as u32;
		if !records.add(n) {
			return 0;
		}
		records.progress(cx);
		if !is_multiplayer(cx.gs) && cx.gs.tutorial.active != 0 {
			cx.gs.tutorial.close();
		}
		let n = dataio::read(&mut TheTutorial, cx, records.here());
		if !records.add(n) {
			return 0;
		}
		if !is_multiplayer(cx.gs) && cx.gs.tutorial.active != 0 {
			Civ3Tutorial::set_active(cx, false);
			Civ3Tutorial::init(cx);
		}
		records.progress(cx);
	}
	let mut foreign = cx.ui.foreign_advisor_record();
	if !records.serialize(cx, foreign.as_mut()) {
		return 0;
	}
	records.progress(cx);
	if !records.serialize(cx, &mut TheReplay) {
		return 0;
	}
	records.progress(cx);
	let network = cx.gs.save_minor >= FIRST_MINOR_WITH_NETWORK;
	if network {
		let n = TheNetQueue.serialize_record(cx, write, records.here());
		if !records.add(n) {
			return 0;
		}
	}
	records.progress(cx);
	if network {
		let n = TheCiv3Peer.serialize_record(cx, write, records.here());
		if n == 0 {
			return 0;
		}
		if !write {
			let rewound = &mut cx.gs.mp_peer.turn_slice;
			let v = (*rewound as u32).wrapping_sub(MP_LOAD_REWIND) as i32;
			*rewound = if v < 0 { 0 } else { v };
		}
		records.add(n);
	}
	if write {
		return if records.write_list(cx, |gs| &mut gs.airbase_list.0)
			&& records.write_list(cx, |gs| &mut gs.victory_location_list.0)
			&& records.write_list(cx, |gs| &mut gs.radar_tower_list.0)
			&& records.write_list(cx, |gs| &mut gs.outpost_list.0)
		{
			records.total
		} else {
			0
		};
	}
	records.progress(cx);
	let id_of = |gs: &GameState, building: MapBuildingRef| gs.map_buildings[building].id;
	clear(cx, |gs| &mut gs.airbase_list.0);
	if !records.read_list(
		cx,
		|gs| &mut gs.airbase_list.0,
		|gs| gs.game.airbase_count,
		|cx| made(cx, airfield_construct),
		id_of,
		|_, _| {},
	) {
		return 0;
	}
	clear(cx, |gs| &mut gs.victory_location_list.0);
	if !records.read_list(
		cx,
		|gs| &mut gs.victory_location_list.0,
		|gs| gs.game.victory_location_count,
		|cx| made(cx, victory_location_construct),
		id_of,
		|_, _| {},
	) {
		return 0;
	}
	clear(cx, |gs| &mut gs.radar_tower_list.0);
	if !records.read_list(
		cx,
		|gs| &mut gs.radar_tower_list.0,
		|gs| gs.game.radar_tower_count,
		|cx| made(cx, radar_tower_construct),
		id_of,
		|_, _| {},
	) {
		return 0;
	}
	clear(cx, |gs| &mut gs.outpost_list.0);
	if !records.read_list(
		cx,
		|gs| &mut gs.outpost_list.0,
		|gs| gs.game.outpost_count,
		|cx| made(cx, outpost_construct),
		id_of,
		|_, _| {},
	) {
		return 0;
	}
	if !cx.ui.turns_started() {
		cx.ui.start_turns(cx.gs, cx.es);
	}
	setup_trade_network(cx);
	cx.ui.reset_screens(cx.gs, cx.es);
	records.progress(cx);
	if cx.gs.game.flags & Game::KEEP_RANDOM_STATE == 0 {
		cx.gs.game.random.state = civ3_core::timer::milliseconds();
	}
	if let Some(selected) = selected {
		cx.ui.select_unit(cx.gs, cx.es, Some(selected), 0);
	}
	records.total
}

/// After a load's records (0x005d2150, a method of the map that reads none of
/// it): each player's automatic improvements and trade connections computed
/// again, the barbarians' (player 0) not, then the network's resources.
pub fn setup_trade_network(cx: &mut Cx<'_>) {
	civ3_core::process::debug_output(STR_BUILDING_TRADE_NETWORK);
	let in_game = |gs: &GameState, player_slot: u32| {
		let id = gs.players[player_slot as usize].id;
		gs.game.active_players & (1u32 << ((id as u32) & 31)) != 0
	};
	// Players 1 to 31: the barbarians have no network.
	for i in 1..Leader::COUNT {
		if in_game(cx.gs, i) {
			Leader::update_free_buildings(cx.gs, i as i32);
		}
	}
	for i in 1..Leader::COUNT {
		if in_game(cx.gs, i) {
			PathManager::compute_city_net(cx, i as i32, false, false, -1);
		}
	}
	PathManager::recompute_all_trade(cx, true);
}

impl Civ3Tutorial {
	/// Where it runs: its texts freed (none after) and it stopped, as
	/// set_active(false) does; nothing where it does not.
	pub fn close(&mut self) {
		if self.active == 0 {
			return;
		}
		for text in self.texts.iter_mut() {
			*text = None;
		}
		self.active = 0;
	}

	/// (0x005b0b50) Its texts loaded where it does not run yet: the four lines
	/// after text\tutorial.txt's #VARIABLES (as the scenario's folders resolve
	/// the name), each in a block of its own, and it running; 1 where the file
	/// or the key is missing, which leaves it as it was, else 0.
	pub fn init(cx: &mut Cx<'_>) -> bool {
		let mut reader = TextReader::new();
		if cx.gs.tutorial.active != 0 {
			reader.destruct();
			return false;
		}
		reader.init(0x104);
		let name = cx.gs.tutorial_file.get();
		let path = Scenario::resolve(cx, name, true).to_vec();
		if reader.open(cx.es, Some(&path), Some(source_literals::STR_VARIABLES)) {
			reader.destruct();
			return true;
		}
		for text in &mut cx.gs.tutorial.texts {
			// A line past the file's end (read_line's null) is an empty
			// text, where the original's strlen reads through null.
			let line = cstr::view(reader.read_line().unwrap_or_default()).to_vec();
			*text = Some(line);
		}
		reader.close();
		cx.gs.tutorial.active = 1;
		reader.destruct();
		false
	}

	/// It started (its texts loaded, init's result) where it does not
	/// run yet, or stopped (unload), as the preferences' check box and the
	/// game's start and load ask (0x005b0b00); false but for the load.
	pub fn set_active(cx: &mut Cx<'_>, on: bool) -> bool {
		if on {
			return cx.gs.tutorial.active == 0 && Civ3Tutorial::init(cx);
		}
		cx.gs.tutorial.close();
		false
	}
}
