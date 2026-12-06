//! The ends of the game's objects that the players, the game and the cities
//! hold, and the players' arrays by record: the deleting destructors of
//! their classes' vtables (slot 0: the destructor, then the object freed for
//! flags bit 0), the destructors under them, the player's arrays allocated,
//! cleared and freed, a date of a turn and an espionage constructed.
//! Original MSVC exception registrations are omitted.
//!
//! An object of an arena is freed by its removal from the arena; one that
//! is a member of another, or an original global, is freed with what holds
//! it, so a deleting destructor of one with bit 0 has nothing of its own to
//! free (no caller asks it to).
//!
//! The constructors' and the records' blocks point into the object that
//! holds the record: a record's place (`BlockBound`) is that object and the
//! record's offset in it, as the original's `this` is, and the helpers below
//! set a record's block at its place.

use civ3_base::layout::{self, SavedRange};
use civ3_base::raw::Raw;
use civ3_base::{Handle, record_code, string, vtable};

use crate::city::{
	Citizen, CitizenRef, City, CityBuildings, CityPopulation, CityRef, city_population_block,
};
use crate::engine::dataio::{BlockBound, BlockOwner, DataIO, DataIOBase};
use crate::engine::saved_fields::write_saved_record;
use crate::game::{Date, Game};
use crate::id_list::{
	AirbaseIdList, CitizensList, CityIdList, ColonyIdList, IdItem, OutpostIdList, RadarTowerIdList,
	UnitList, VictoryLocationIdList,
};
use crate::list_classes::{
	NodeStore, list_item_vtable, player_hash_base_vtable, tile_units_vtable,
};
use crate::player::{
	Culture, Espionage, Player, PlayerHash, TripleList, TripleNode, TripleNodeRef, espionage_block,
};
use crate::state::{Cx, GameState};
use crate::unit::{TileUnits, Unit, UnitRef};

string!(str_espn = b"Espn");

// ------------------------------------------------------------------ places

/// The place of an object of an arena: the object itself, at its start.
pub fn place_of<T: 'static>(handle: Handle<T>) -> BlockBound {
	BlockBound {
		owner: BlockOwner::object(handle),
		offset: 0,
	}
}

/// The place of an object at an original global's address.
pub fn global_place(address: u32) -> BlockBound {
	BlockBound {
		owner: BlockOwner::Global(address),
		offset: 0,
	}
}

/// The place of a frame's object, which no walk of the game names.
pub fn frame_place() -> BlockBound {
	BlockBound {
		owner: BlockOwner::Frame,
		offset: 0,
	}
}

/// The place of a member at `offset` in the object at `place`.
pub fn member_place(place: BlockBound, offset: u32) -> BlockBound {
	BlockBound {
		owner: place.owner,
		offset: place.offset + offset,
	}
}

/// The place of player `player` among the players.
pub fn player_place(player: i32) -> BlockBound {
	let size = <Player as layout::OriginalLayout>::LAYOUT.size;
	global_place(
		civ3_base::symbols::globals::players.wrapping_add((player as u32).wrapping_mul(size)),
	)
}

/// `range` as the bytes of the object that holds its record at `at`.
fn rebased(range: &SavedRange, at: u32) -> SavedRange {
	SavedRange {
		first: range.first + at,
		last: range.last + at,
		..*range
	}
}

/// set_block(this, range): the block of `range` of the record at `place`.
pub fn set_block_at(io: &mut DataIOBase, place: BlockBound, range: &SavedRange) {
	io.set_block_of(place.owner, &rebased(range, place.offset));
}

/// write_saved_record of the record at `place`: its block, then `range` of
/// `object` written at `record`.
pub fn write_record_at<V: layout::SavedFields + ?Sized>(
	io: &mut DataIOBase,
	place: BlockBound,
	object: &V,
	range: &SavedRange,
	record: &mut [u8],
) -> u32 {
	let n = write_saved_record(io, place.owner, object, range, record);
	set_block_at(io, place, range);
	n
}

/// read_saved_record of the record at `place`.
pub fn read_record_at<V: layout::SavedFields + ?Sized>(
	io: &mut DataIOBase,
	place: BlockBound,
	object: &mut V,
	range: &SavedRange,
	record: &[u8],
) -> u32 {
	let n = crate::engine::saved_fields::read_saved_record(io, place.owner, object, range, record);
	set_block_at(io, place, range);
	n
}

/// The DataIO's constructor on a record in place: no block, and the FOURCC
/// "XXXX", which the derived classes' constructors replace; it leaves
/// last_error as the memory has it.
pub fn construct_dataio(io: &mut DataIOBase) {
	let last_error = io.last_error;
	*io = DataIOBase::new();
	io.last_error = last_error;
}

/// The DataIO's destructor: the base's vtable back.
pub fn destruct_dataio(io: &mut DataIOBase) {
	io.vtable = vtable!(dataio_vtable);
}

// ------------------------------------------------- saves and heap blocks

/// The bytes of a saved game from `at` on: none past its end, where the
/// original reads on into the heap.
pub fn save_tail(bytes: &[u8], at: u32) -> &[u8] {
	bytes.get(at as usize..).unwrap_or(&[])
}

/// A value at `at` of a saved game's bytes, its bytes past the save's end
/// zero.
pub fn save_load<T: Raw>(bytes: &[u8], at: u32) -> T {
	let tail = save_tail(bytes, at);
	let mut word = [0u8; 8];
	let n = T::SIZE.min(tail.len());
	word[..n].copy_from_slice(&tail[..n]);
	T::load_le(&word[..T::SIZE])
}

/// `n` bytes of a saved game from `at`, those past its end zero.
pub fn save_block(bytes: &[u8], at: u32, n: u32) -> Vec<u8> {
	let tail = save_tail(bytes, at);
	let mut block = vec![0u8; n as usize];
	let held = tail.len().min(n as usize);
	block[..held].copy_from_slice(&tail[..held]);
	block
}

/// The heap's limit, past which malloc refuses a request (0x0064a0be).
pub const heap_limit: u64 = 0xffff_ffe0;

/// A block from operator new of `count` elements of `size` bytes each, its
/// elements zero; none where the request is past the heap's limit. The
/// original's request is the 32-bit product, which wraps for counts too
/// large for it and gives a block too small for them.
pub fn heap_array<T: Default + Clone>(count: u32, size: u32) -> Option<Vec<T>> {
	let bytes = u64::from(count) * u64::from(size);
	if bytes > heap_limit {
		return None;
	}
	Some(vec![T::default(); count as usize])
}

// --------------------------------------------------------------- the items

impl IdItem {
	/// Slot 0, the scalar deleting destructor of the list item base, whose
	/// destructor does nothing else. An item is the base of the object its
	/// list holds, which that object's own slot frees.
	pub fn delete_with(&mut self, flags: u32) {}
}

impl Date {
	/// A date of a turn: the date at the time scale's start, then at `turn`.
	pub fn new_at_turn(gs: &GameState, place: BlockBound, turn: i32) -> Self {
		let mut date = Date::new(gs, place.owner, place.offset);
		date.set_turn(gs, turn);
		date
	}
}

impl CitizensList {
	/// The city's citizens' list ended, each citizen deleted (its slot 0
	/// with 1).
	pub fn destruct(cx: &mut Cx<'_>, city: CityRef) {
		let citizens = cx.gs.cities[city].citizens.delete_items();
		for citizen in citizens {
			Citizen::delete_with(cx.gs, citizen, 1);
		}
	}

	/// The list ended, and with bit 0 freed with the city that holds it.
	pub fn delete_with(cx: &mut Cx<'_>, city: CityRef, flags: u32) {
		CitizensList::destruct(cx, city);
	}
}

impl Citizen {
	/// A citizen's list item's slot 0: the citizen's deleting destructor,
	/// from the item 0x1c into it.
	pub fn delete_with(gs: &mut GameState, citizen: CitizenRef, flags: u32) {
		Citizen::delete_this(gs, citizen, flags);
	}

	/// Its destructor, its bases' (its item's as it ends, then the
	/// DataIO's), and with bit 0 the citizen freed.
	pub fn delete_this(gs: &mut GameState, citizen: CitizenRef, flags: u32) {
		let c = &mut gs.citizens[citizen];
		c.list_item.vtable = list_item_vtable;
		destruct_dataio(&mut c.io);
		if flags & 1 != 0 {
			gs.citizens.remove(citizen);
		}
	}
}

impl CityBuildings {
	/// Slot 0: the destructor; a city's buildings are freed with the city.
	pub fn delete_this(&mut self, flags: u32) {
		self.destruct();
	}

	/// Its entries freed, then the DataIO's destructor.
	pub fn destruct(&mut self) {
		self.entries = None;
		destruct_dataio(&mut self.io);
	}
}

/// The place of a city's population.
fn population_place(city: CityRef) -> BlockBound {
	member_place(
		place_of(city),
		civ3_base::original_offset!(City, "population"),
	)
}

impl CityPopulation {
	/// Slot 0: the DataIO's destructor; it is freed with its city.
	pub fn delete_this(&mut self, flags: u32) {
		destruct_dataio(&mut self.io);
	}

	/// Its record, the two dwords at 0x1c, written at `bytes`.
	pub fn write(gs: &mut GameState, city: CityRef, bytes: &mut [u8]) -> u32 {
		let p = &mut gs.cities[city].population;
		let mut io = p.io;
		let n = write_record_at(
			&mut io,
			population_place(city),
			&*p,
			&city_population_block,
			bytes,
		);
		p.io = io;
		n
	}

	/// Its record's size: the block set to the two dwords at 0x1c first.
	pub fn record_size(gs: &mut GameState, city: CityRef) -> u32 {
		let p = &mut gs.cities[city].population;
		set_block_at(&mut p.io, population_place(city), &city_population_block);
		p.io.block_record_size()
	}
}

// ---------------------------------------------------------- the game's lists

/// The end of a list of the game's that owns its objects: each object
/// deleted (its slot 0 with 1), its slots freed.
macro_rules! owning_list_ends {
	($($list:ident: $field:ident, $delete:expr;)*) => {$(
		impl $list {
			pub fn destruct(cx: &mut Cx<'_>) {
				let items = cx.gs.$field.delete_items();
				for item in items {
					$delete(cx, item);
				}
			}

			/// The destructor; the list is a global, freed with the game.
			pub fn delete_with(cx: &mut Cx<'_>, flags: u32) {
				$list::destruct(cx);
			}
		}
	)*};
}

owning_list_ends! {
	CityIdList: city_list, |cx: &mut Cx<'_>, city| City::delete_with(cx, city, 1);
	ColonyIdList: colony_list, |cx: &mut Cx<'_>, b| crate::tile::MapBuilding::delete_with(cx, b, 1);
	AirbaseIdList: airbase_list, |cx: &mut Cx<'_>, b| crate::tile::MapBuilding::delete_with(cx, b, 1);
	OutpostIdList: outpost_list, |cx: &mut Cx<'_>, b| crate::tile::MapBuilding::delete_with(cx, b, 1);
	RadarTowerIdList: radar_tower_list, |cx: &mut Cx<'_>, b| crate::tile::MapBuilding::delete_with(cx, b, 1);
	VictoryLocationIdList: victory_location_list, |cx: &mut Cx<'_>, b| crate::tile::MapBuilding::delete_with(cx, b, 1);
	UnitList: unit_list, |cx: &mut Cx<'_>, unit| Unit::delete_with(cx, unit, 1);
}

impl TileUnits {
	/// Empty, with no slots, and a lookup outside them 0 until the game's
	/// start sets it to -1.
	pub fn new() -> Self {
		TileUnits {
			vtable: tile_units_vtable,
			slots: None,
			free_head: -1,
			free_count: 0,
			last: -1,
			capacity: 0,
			no_unit: 0,
		}
	}

	/// Its slots freed.
	pub fn destruct(&mut self) {
		self.slots = None;
	}

	/// The destructor; the list is a global, freed with the game.
	pub fn delete_with(&mut self, flags: u32) {
		self.destruct();
	}
}

// The exit's destroyers of the game's lists by id (game_statics.rs
// constructs them): each list's destructor on its global, and the tiles'
// units' block freed.
pub fn city_list_destroy(cx: &mut Cx<'_>) {
	CityIdList::destruct(cx);
}

pub fn colony_list_destroy(cx: &mut Cx<'_>) {
	ColonyIdList::destruct(cx);
}

pub fn airbase_list_destroy(cx: &mut Cx<'_>) {
	AirbaseIdList::destruct(cx);
}

pub fn radar_tower_list_destroy(cx: &mut Cx<'_>) {
	RadarTowerIdList::destruct(cx);
}

pub fn outpost_list_destroy(cx: &mut Cx<'_>) {
	OutpostIdList::destruct(cx);
}

pub fn victory_location_list_destroy(cx: &mut Cx<'_>) {
	VictoryLocationIdList::destruct(cx);
}

pub fn unit_list_destroy(cx: &mut Cx<'_>) {
	UnitList::destruct(cx);
}

pub fn tile_units_destroy(gs: &mut GameState) {
	gs.tile_units.destruct();
}

/// The players' array, each element's destructor from the last.
pub fn players_destroy(gs: &mut GameState) {
	for k in (0..Player::count as usize).rev() {
		gs.players[k].destruct_base();
	}
}

/// The game's destructor on its global.
pub fn game_destroy(gs: &mut GameState) {
	gs.game.destruct_base();
}

/// The line renderer's destructor on its global: its class's own, which
/// writes nothing.
pub fn opengl_renderer_destroy(cx: &mut Cx<'_>) {}

// ----------------------------------------------------------------- the game

impl Game {
	/// Its arrays by continent (with their count), tech and building freed,
	/// the rest of its arrays, then its members' destructors (its plague's
	/// and the plague's dates', its date's) and its records'. The game's own
	/// destructor (0x00539860) is the same code.
	pub fn destruct_base(&mut self) {
		let g = self;
		if g.per_continent.is_some() {
			g.per_continent = None;
			g.continent_count = 0;
		}
		g.per_tech_1 = None;
		g.wonder_cities = None;
		g.wonders_built = None;
		g.free_kind_arrays();
		destruct_dataio(&mut g.plague.checked.io);
		destruct_dataio(&mut g.plague.start.io);
		destruct_dataio(&mut g.plague.io);
		destruct_dataio(&mut g.date.io);
		destruct_dataio(&mut g.io);
	}

	/// The base's slot 0: the destructor; the game is a global, freed with
	/// the process.
	pub fn delete_this_base(&mut self, flags: u32) {
		self.destruct_base();
	}

	pub fn delete_this(&mut self, flags: u32) {
		self.destruct_base();
	}
}

// --------------------------------------------------------------- the player

impl PlayerHash {
	/// A player's table of improvements without building them: no buckets
	/// and the mask of the first 32.
	pub fn new_base() -> Self {
		PlayerHash {
			vtable: player_hash_base_vtable,
			count: 0,
			bucket_count: 0,
			buckets: None,
			mask: 0x1f,
		}
	}

	/// Its buckets freed, with the base's vtable (the table's destructor
	/// leaves it the base's).
	pub fn destruct_base(&mut self) {
		self.vtable = player_hash_base_vtable;
		self.buckets = None;
	}

	/// A key's bucket, by the mask of the buckets' count less one.
	pub fn bucket_for(&mut self, key: i32) -> u32 {
		self.mask & key as u32
	}

	/// Its deleting destructor; the table is freed with its player.
	pub fn delete_with(&mut self, flags: u32) {
		self.destruct_base();
	}

	/// Too sparse past 64 buckets for fewer than a sixteenth of them.
	pub fn too_sparse(&mut self) -> u32 {
		let buckets = self.bucket_count;
		if buckets <= 64 {
			return 0;
		}
		let scaled = (self.count as u32) << 4;
		u32::from((scaled as i32) < buckets)
	}

	/// Too full for more than half its buckets' count of keys; the dword's
	/// upper bits are the doubled count's.
	pub fn too_full(&mut self) -> u32 {
		let twice = 2u32.wrapping_mul(self.count as u32);
		let full = (twice as i32) > self.bucket_count;
		(twice & !0xff) | u32::from(full)
	}
}

impl TripleNode {
	/// Slot 0, its scalar deleting destructor: the node's destructor does
	/// nothing; with bit 0 it is freed from its list's nodes.
	pub fn delete_with(nodes: &mut NodeStore<TripleNode>, node: TripleNodeRef, flags: u32) {
		if flags & 1 != 0 {
			nodes.remove(node);
		}
	}
}

impl TripleList {
	/// Its destructor; a list is freed with its player or the network
	/// object.
	pub fn delete_with(&mut self, flags: u32) -> &mut TripleList {
		self.destruct();
		self
	}
}

impl Culture {
	/// Slot 0: the DataIO's destructor; it is freed with its player.
	pub fn delete_this(&mut self, flags: u32) {
		destruct_dataio(&mut self.io);
	}
}

impl Espionage {
	/// An espionage of a kind (1 the diplomat's, 2 the spy's) at `place`:
	/// the DataIO, the base's vtable, no owner, its kind, "ESPN" and its
	/// block, 0x1c to 0x3b.
	pub fn new(kind: i32, place: BlockBound) -> Self {
		let mut e = Espionage {
			io: DataIOBase::new(),
			..Espionage::default()
		};
		e.io.vtable = vtable!(espionage_base_vtable);
		e.owner = -1;
		e.kind = kind;
		e.io.fourcc = record_code(str_espn.get(), true);
		set_block_at(&mut e.io, place, &espionage_block);
		e
	}

	/// Slot 0, which its two kinds' vtables share: the DataIO's destructor;
	/// it is freed with its player.
	pub fn delete_this(&mut self, flags: u32) {
		destruct_dataio(&mut self.io);
	}

	pub fn new_spy(place: BlockBound) -> Self {
		let mut e = Espionage::new(2, place);
		e.io.vtable = vtable!(espionage_vtable_2);
		e
	}

	pub fn new_diplomat(place: BlockBound) -> Self {
		let mut e = Espionage::new(1, place);
		e.io.vtable = vtable!(espionage_vtable_1);
		e
	}
}

impl Player {
	/// Its arrays freed, then its members' destructors: the table's buckets,
	/// its lists' nodes, the ring cleared, its records'. The player's own
	/// destructor (0x005399b0) is the same code.
	pub fn destruct_base(&mut self) {
		self.free_arrays();
		self.free_landmass_arrays();
		self.hash.destruct_base();
		for list in self.lists_1ed0.iter_mut().rev() {
			list.destruct();
		}
		for list in self.hotseat_offers.iter_mut().rev() {
			list.destruct();
		}
		self.research_goals.destruct();
		destruct_dataio(&mut self.spy_espionage.io);
		destruct_dataio(&mut self.diplomat_espionage.io);
		destruct_dataio(&mut self.culture.io);
		for list in self.lists.iter_mut().rev() {
			list.destruct();
		}
		destruct_dataio(&mut self.io);
	}

	/// Its arrays by record freed, and none allocated.
	pub fn free_arrays(&mut self) {
		let p = self;
		p.building_counts = None;
		p.improvements_ordered = None;
		p.improvement_weights = None;
		p.small_wonder_cities = None;
		p.small_wonders_announced = None;
		p.unit_type_counts = None;
		p.units_ordered = None;
		p.unit_weights = None;
		p.spaceship_parts = None;
		p.unknown_1614 = None;
		p.spare_resources = None;
		p.arrays_allocated = 0;
	}

	/// Its five arrays by landmass freed, and its count of landmasses none.
	pub fn free_landmass_arrays(&mut self) {
		let p = self;
		p.unknown_1600 = None;
		p.unknown_1604 = None;
		p.unknown_1608 = None;
		p.unknown_160c = None;
		p.cities_on_landmass = None;
		p.landmass_count = 0;
	}

	/// The base's slot 0: the destructor; a player is freed with the
	/// players' array.
	pub fn delete_this_base(&mut self, flags: u32) {
		self.destruct_base();
	}

	pub fn delete_this(&mut self, flags: u32) {
		self.destruct_base();
	}

	/// Its arrays by record, unfilled but for the resources' trades, each
	/// of the three bytes 0, 0, 1 (a trade with none of its own); none for
	/// a count of none, and none where the heap refuses the block. A count
	/// whose bytes wrap at 32 bits gets no block where the original's is
	/// too small for it.
	pub fn allocate_arrays(gs: &mut GameState, player: i32) {
		let scenario = &gs.scenario;
		let (buildings, unit_types, parts, goods) = (
			scenario.building_count,
			scenario.unit_type_count,
			scenario.rules.spaceship_part_count,
			scenario.resource_count,
		);
		let p = &mut gs.players[player as usize];
		if buildings != 0 {
			let n = buildings as u32;
			p.building_counts = heap_array(n, 2);
			p.improvements_ordered = heap_array(n, 2);
			p.improvement_weights = heap_array(n, 2);
			p.small_wonder_cities = heap_array(n, 4);
			p.small_wonders_announced = heap_array(n, 1);
		}
		if unit_types != 0 {
			let n = unit_types as u32;
			p.unit_type_counts = heap_array(n, 2);
			p.units_ordered = heap_array(n, 2);
			p.unit_weights = heap_array(n, 2);
		}
		if parts != 0 {
			p.spaceship_parts = heap_array(parts as u32, 2);
		}
		if goods != 0 {
			let entries = u64::from(goods as u32) * u64::from(Player::count);
			let bytes = entries * 3;
			let mut trades: Option<Vec<u8>> =
				(bytes <= heap_limit).then(|| vec![0; bytes as usize]);
			if let Some(trade) = trades.as_mut()
				&& ((entries as u32).wrapping_sub(1) as i32) >= 0
			{
				for i in 0..entries as usize {
					trade[3 * i] = 0;
					trade[3 * i + 1] = 0;
					trade[3 * i + 2] = 1;
				}
			}
			p.unknown_1614 = trades;
			p.spare_resources = heap_array(goods as u32, 1);
		}
		p.arrays_allocated = 1;
	}

	/// Its arrays emptied: counts, orders and weights 0, the small wonders'
	/// cities none, the resources' trades and spares 0. The stores stop at
	/// each array's end, and skip an array the heap refused, where the
	/// original's run on past a wrapped block or through null.
	pub fn clear_arrays(gs: &mut GameState, player: i32) {
		let scenario = &gs.scenario;
		let (buildings, unit_types, parts, goods) = (
			scenario.building_count,
			scenario.unit_type_count,
			scenario.rules.spaceship_part_count,
			scenario.resource_count,
		);
		let p = &mut gs.players[player as usize];
		fn fill<T: Copy>(array: &mut Option<Vec<T>>, count: u64, value: T) {
			if let Some(items) = array {
				for item in items.iter_mut().take(count.min(usize::MAX as u64) as usize) {
					*item = value;
				}
			}
		}
		// The counts as the original's loops run them: none for a count below 1.
		let count = |n: i32| u64::try_from(n).unwrap_or(0);
		let buildings = count(buildings);
		fill(&mut p.building_counts, buildings, 0);
		fill(&mut p.improvements_ordered, buildings, 0);
		fill(&mut p.improvement_weights, buildings, 0);
		fill(&mut p.small_wonder_cities, buildings, -1);
		fill(&mut p.small_wonders_announced, buildings, 0);
		let unit_types = count(unit_types);
		fill(&mut p.unit_type_counts, unit_types, 0);
		fill(&mut p.units_ordered, unit_types, 0);
		fill(&mut p.unit_weights, unit_types, 0);
		fill(&mut p.spaceship_parts, count(parts), 0);
		// Each good's three bytes for each player, the bytes as the
		// original's loop goes through them all.
		let goods = count(goods);
		fill(&mut p.unknown_1614, goods * u64::from(Player::count) * 3, 0);
		fill(&mut p.spare_resources, goods, 0);
	}

	/// Its five arrays by landmass, of `count` dwords each, unfilled; none
	/// for none.
	pub fn allocate_landmass_arrays(&mut self, count: i32) {
		let p = self;
		p.landmass_count = count;
		if count == 0 {
			return;
		}
		let count = count as u32;
		p.unknown_1600 = heap_array(count, 4);
		p.unknown_1604 = heap_array(count, 4);
		p.unknown_1608 = heap_array(count, 4);
		p.unknown_160c = heap_array(count, 4);
		p.cities_on_landmass = heap_array(count, 4);
	}
}

// ------------------------------------------------- the cities and the units

impl City {
	/// The city base's slot 0: its destructor, its vtables the base's, then
	/// its members' (its animation's end, its CTPG's DataIO, its timers'
	/// storage freed, its date's and bitmaps' DataIOs, its population's, its
	/// citizens' list ended with each citizen deleted, its buildings'
	/// entries freed and their DataIO's), then its own, its item's vtable
	/// the list item's; and with bit 0 the city freed.
	pub fn delete_this_base(cx: &mut Cx<'_>, city: CityRef, flags: u32) {
		City::destruct_base(cx, city);
		if flags & 1 != 0 {
			cx.gs.cities.remove(city);
		}
	}

	/// The city's slot 0: its destructor, its vtables the city's, then the
	/// base's; and with bit 0 the city freed.
	pub fn delete_this(cx: &mut Cx<'_>, city: CityRef, flags: u32) {
		City::delete_this_base(cx, city, flags);
	}

	/// The list item's slot 0 (0x1c into the city): the city's deleting
	/// destructor, through its record's slot 0.
	pub fn delete_with(cx: &mut Cx<'_>, city: CityRef, flags: u32) {
		let mut record = city;
		DataIO::delete_this(&mut record, cx, flags);
	}

	fn destruct_base(cx: &mut Cx<'_>, city: CityRef) {
		{
			let c = &mut cx.gs.cities[city];
			c.io.vtable = vtable!(city_base_vtable);
			c.item_vtable = crate::list_classes::city_base_item_vtable;
		}
		let Cx { gs, es, .. } = cx;
		gs.cities[city].animation.destruct(es);
		{
			let c = &mut cx.gs.cities[city];
			destruct_dataio(&mut c.ctpg.io);
			c.timer_vector.destruct();
			destruct_dataio(&mut c.founded.io);
			destruct_dataio(&mut c.improvements_too.io);
			destruct_dataio(&mut c.improvements.io);
			destruct_dataio(&mut c.population.io);
		}
		CitizensList::destruct(cx, city);
		let c = &mut cx.gs.cities[city];
		c.buildings.destruct();
		c.item_vtable = list_item_vtable;
		destruct_dataio(&mut c.io);
	}
}

impl Unit {
	/// The list item's slot 0 (0x1c into the unit): the unit's deleting
	/// destructor, through its record's slot 0.
	pub fn delete_with(cx: &mut Cx<'_>, unit: UnitRef, flags: u32) {
		let mut record = unit;
		DataIO::delete_this(&mut record, cx, flags);
	}
}

#[cfg(test)]
mod tests;
