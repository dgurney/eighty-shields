//! The game's records' classes (their DataIO bases): each class's slots,
//! the functions its vtable held, as the `DataIO` trait's methods of the
//! record that names it: an arena's handle, or a key of the record's place
//! in the game's state (`TheGame`, `DateAt`, `PlayerAt`,...), each beside
//! its class. A class's identity is its base's `vtable`. A slot that
//! another file defines is that file's function, which the impl calls; the
//! impl holds those that this file defines. The interface's two records
//! (the main screen's CNSL and the foreign advisor's) implement the trait
//! in `civ3-ui`.

use civ3_base::diagnostics::vtable_purecall_trap;
use civ3_base::vtable;

use crate::city::{
	BitmapAt, Citizen, CitizenRef, City, CityBuildings, CityBuildingsOf, CityCtpg, CityCtpgOf,
	CityPopulation, CityPopulationOf, CityRef,
};
use crate::engine::dataio::{DataIO, DataIOBase, Transfer, delete_object};
use crate::game::{Date, DateAt, Game, Plague, TheGame, ThePlague};
use crate::hall_of_fame::{CampaignEntryAt, TheCampaignRecord};
use crate::map::tile::{tile_read, tile_record_size, tile_write};
use crate::map::{Continent, ContinentRef, Map, TheMap, Tile, TileRef};
use crate::net::mp_object::{MpObject, TheMpObject};
use crate::net::net_queue::{NetQueue, TheNetQueue};
use crate::palace::PalaceAt;
use crate::player::{CultureOf, Espionage, EspionageOf, Player, PlayerAt};
use crate::replay::{Replay, ReplayEntry, ReplayEntryRef, ReplayTurn, ReplayTurnRef, TheReplay};
use crate::scenario::{Scenario, TheScenario};
use crate::score::{History, TheHistory};
use crate::state::{Cx, GameState};
use crate::tile::{MapBuildingRef, airbase_block, map_building_block};
use crate::tutorial::TheTutorial;
use crate::ui::screens::screen_statics::tutorial_delete;
use crate::unit::{Unit, UnitEscorters, UnitEscortersOf, UnitRef};

impl Espionage {
	/// espionage_base_vtable's slot 0x14, pure in the base; the diplomat's and
	/// the spy's classes give it.
	pub fn can_run_mission(gs: &GameState, player: i32, slot: i32) -> u8 {
		let p = &gs.players[player as usize];
		let record = if slot == 0 {
			&p.diplomat_espionage
		} else {
			&p.spy_espionage
		};
		let table = record.io.vtable;
		if table == vtable!(espionage_vtable_1) {
			Espionage::diplomat_can_run_mission(gs, player, slot)
		} else if table == vtable!(espionage_vtable_2) {
			Espionage::spy_can_run_mission(gs, player, slot)
		} else {
			vtable_purecall_trap("espionage_base_vtable", 0x14, "_purecall")
		}
	}
}

/// A city's CITY record (city_vtable, and city_base_vtable while only the
/// base is made): the base's write, read and size, each class's slot 0.
impl DataIO for CityRef {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.cities[*self].io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		if self.dataio_class(cx) == vtable!(city_vtable) {
			City::delete_this(cx, *self, flags)
		} else {
			City::delete_this_base(cx, *self, flags)
		}
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		City::write(cx, *self, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		City::read(cx, *self, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		City::record_size(cx, *self)
	}
}

/// A city's buildings' record (city_buildings_vtable).
impl DataIO for CityBuildingsOf {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.cities[self.0].buildings.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		cx.gs.cities[self.0].buildings.delete_this(flags)
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		CityBuildings::write(cx, self.0, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		CityBuildings::read(cx, self.0, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		CityBuildings::record_size(cx.gs, self.0)
	}
}

/// A city's POPD record (city_population_vtable).
impl DataIO for CityPopulationOf {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.cities[self.0].population.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		cx.gs.cities[self.0].population.delete_this(flags)
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		CityPopulation::write(cx.gs, self.0, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		CityPopulation::read(cx.gs, self.0, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		CityPopulation::record_size(cx.gs, self.0)
	}
}

/// A city's BITM records (bitmap_vtable): the base's write and read of
/// their one block.
impl DataIO for BitmapAt {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		match *self {
			BitmapAt::improvements(city) => &mut cx.gs.cities[city].improvements.io,
			BitmapAt::improvements_too(city) => &mut cx.gs.cities[city].improvements_too.io,
		}
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		delete_object(self, cx, flags)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		self.io(cx).block_record_size()
	}
}

/// A city's CTPG record (city_ctpg_vtable).
impl DataIO for CityCtpgOf {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.cities[self.0].ctpg.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		delete_object(self, cx, flags)
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		CityCtpg::write(cx.gs, self.0, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		CityCtpg::read(cx.gs, self.0, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		CityCtpg::record_size(cx.gs, self.0)
	}
}

/// A citizen's record (citizen_vtable): the base's write and read of its
/// one block.
impl DataIO for CitizenRef {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.citizens[*self].io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		Citizen::delete_this(cx.gs, *self, flags)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		self.io(cx).block_record_size()
	}
}

/// A date's DATE record (date_vtable).
impl DataIO for DateAt {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		match *self {
			DateAt::game => &mut cx.gs.game.date.io,
			DateAt::plague_start => &mut cx.gs.game.plague.start.io,
			DateAt::plague_checked => &mut cx.gs.game.plague.checked.io,
			DateAt::founded(city) => &mut cx.gs.cities[city].founded.io,
		}
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		delete_object(self, cx, flags)
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		Date::write(cx.gs, *self, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		Date::read(cx.gs, *self, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		Date::record_size(cx.gs, *self)
	}
}

/// The game's GAME record (game_vtable, and game_base_vtable while only
/// the base is made): the base's write, read and size, each class's slot
/// 0.
impl DataIO for TheGame {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.game.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		if self.dataio_class(cx) == vtable!(game_vtable) {
			cx.gs.game.delete_this(flags)
		} else {
			cx.gs.game.delete_this_base(flags)
		}
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		Game::write(cx, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		Game::read(cx, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		Game::record_size(cx.gs)
	}
}

/// The game's plague's PLGI record (plague_vtable).
impl DataIO for ThePlague {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.game.plague.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		cx.gs.game.plague.delete_this(flags)
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		Plague::write(cx, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		Plague::read(cx, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		Plague::record_size(cx.gs)
	}
}

/// The history's HIST record (history_vtable).
impl DataIO for TheHistory {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.history.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		cx.gs.history.delete_this(flags)
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		History::write(cx.gs, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		History::read(cx.gs, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		History::record_size(cx.gs)
	}
}

/// The multiplayer object's PEER record (mp_object_vtable): the base's
/// write of its one block. Its read is MpObject::read_file, which the
/// original's slot hands the record's bytes as its FILE*: they are the
/// bytes the base's read reads.
impl DataIO for TheMpObject {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.mp_object.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		cx.gs.mp_object.delete_object(flags)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		MpObject::read_file(cx, bytes) as u32
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		self.io(cx).block_record_size()
	}
}

/// The multiplayer object's queue's NETQ record (net_queue_vtable).
impl DataIO for TheNetQueue {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.mp_object.queue.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		cx.gs.mp_object.queue.delete_queue(flags)
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		NetQueue::write(cx.gs, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		cx.gs.mp_object.queue.read_bytes(bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		NetQueue::record_size(cx.gs)
	}
}

/// A palace's PALV record (palace_vtable): the base's write and read of
/// its one block.
impl DataIO for PalaceAt {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.palaces[self.0 as usize].io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		delete_object(self, cx, flags)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		self.io(cx).block_record_size()
	}
}

/// A player's LEAD record (player_vtable, and player_base_vtable while
/// only the base is made): the base's write, read and size, each class's
/// slot 0.
impl DataIO for PlayerAt {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.players[self.0 as usize].io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		if self.dataio_class(cx) == vtable!(player_vtable) {
			cx.gs.players[self.0 as usize].delete_this(flags)
		} else {
			cx.gs.players[self.0 as usize].delete_this_base(flags)
		}
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		Player::write(cx, self.0, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		Player::read(cx, self.0, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		Player::record_size(cx, self.0)
	}
}

/// A player's CULT record (culture_vtable): the base's write and read of
/// its one block.
impl DataIO for CultureOf {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.players[self.0 as usize].culture.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		cx.gs.players[self.0 as usize].culture.delete_this(flags)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		self.io(cx).block_record_size()
	}
}

/// A player's ESPN records (espionage_base_vtable; the diplomat's
/// espionage_vtable_1 and the spy's espionage_vtable_2 add only their slot
/// 0x14): the base's write and read of their one block.
impl DataIO for EspionageOf {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.players[self.player as usize]
			.espionage_record(self.slot)
			.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		cx.gs.players[self.player as usize]
			.espionage_record(self.slot)
			.delete_this(flags)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		self.io(cx).block_record_size()
	}
}

/// The tutorial's TUTR record (tutorial_vtable): the base's write and read
/// of its one block.
impl DataIO for TheTutorial {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.tutorial.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		tutorial_delete(cx, flags)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		self.io(cx).block_record_size()
	}
}

/// A unit's UNIT record (unit_vtable, and unit_base_vtable while only the
/// base is made): the base's write, read and size, each class's slot 0.
impl DataIO for UnitRef {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.units[*self].io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		if self.dataio_class(cx) == vtable!(unit_vtable) {
			Unit::delete_this(cx, *self, flags)
		} else {
			Unit::delete_this_base(cx, *self, flags)
		}
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		Unit::write(cx.gs, *self, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		Unit::read(cx, *self, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		Unit::record_size(cx.gs, *self)
	}
}

/// A unit's IDLS record (unit_escorters_vtable).
impl DataIO for UnitEscortersOf {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.units[self.0].escorters.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		cx.gs.units[self.0].escorters.delete_this(flags)
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		UnitEscorters::write(cx.gs, self.0, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		UnitEscorters::read(cx.gs, self.0, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		UnitEscorters::record_size(cx.gs, self.0)
	}
}

/// A tile's TILE records (tile_dataio_vtable): the tile's base's fields and
/// its own, its record's methods taking the tile from it.
impl DataIO for TileRef {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.tiles[*self].io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		Tile::io_delete_this(cx, *self, flags)
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		tile_write(cx.gs, *self, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		tile_read(cx, *self, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		tile_record_size(cx.gs, *self)
	}
}

/// A landmass's CONT record (continent_vtable): the base's write and read
/// of its one block.
impl DataIO for ContinentRef {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.continents[*self].io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		Continent::vector_delete(cx.gs, *self, flags)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		self.io(cx).block_record_size()
	}
}

/// The records of the colonies (colony_vtable), airbases (airfield_vtable),
/// radar towers (radar_tower_vtable), outposts (outpost_vtable) and victory
/// locations (victory_location_vtable): the base's write and read of their
/// one block, each class's slot 0 and size, which are the same code. Their
/// objects are the map buildings' arena's, which the free takes them out
/// of.
impl DataIO for MapBuildingRef {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.map_buildings[*self].io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		delete_object(self, cx, flags);
		if flags & 1 != 0 {
			cx.gs.map_buildings.remove(*self);
		}
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		self.io(cx).block_record_size()
	}
	/// The building's own fields, whatever the block's bounds name. The
	/// placements write full dwords (victory_location_construct, 0x005dbce0,
	/// sets the holder's dword -1), so the record holds them whole; only an
	/// airbase's holds `airlifted`, its byte at 16.
	fn transfer_object_fields(&mut self, cx: &mut Cx<'_>, transfer: Transfer<'_>) -> bool {
		let table = self.dataio_class(cx);
		let airbase = table == vtable!(airfield_vtable);
		if !airbase
			&& table != vtable!(colony_vtable)
			&& table != vtable!(outpost_vtable)
			&& table != vtable!(radar_tower_vtable)
			&& table != vtable!(victory_location_vtable)
		{
			return false;
		}
		let building = &mut cx.gs.map_buildings[*self];
		if airbase {
			transfer.block(building, &airbase_block);
			return true;
		}
		// The others' fields end at 16 whatever the record's size.
		let fields = map_building_block.size() as usize;
		match transfer {
			Transfer::Write(payload) => {
				payload.fill(0);
				let n = payload.len().min(fields);
				Transfer::Write(&mut payload[..n]).block(building, &map_building_block);
			}
			Transfer::Read(payload) => {
				let n = payload.len().min(fields);
				Transfer::Read(&payload[..n]).block(building, &map_building_block);
			}
		}
		true
	}
}

/// The map's WRLD record (map_io_vtable), whose methods take the map from
/// it: the map's fields, then its tiles' records.
impl DataIO for TheMap {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.scenario.map.world_record
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		Map::world_delete_this(cx, flags)
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		Map::world_write(cx, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		Map::world_read(cx, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		Map::world_record_size(cx)
	}
}

/// The scenario's "BIC " record: the BIQ data's (scenario_base_vtable,
/// 0x0066a654) or the whole object's (scenario_vtable, 0x0066a63c), which
/// share all but slot 0.
impl DataIO for TheScenario {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.scenario.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		if self.dataio_class(cx) == vtable!(scenario_vtable) {
			Scenario::delete_this(cx, flags)
		} else {
			Scenario::base_delete_this(cx, flags)
		}
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		Scenario::write(cx, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		Scenario::read(cx, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		Scenario::record_size(cx)
	}
}

/// The replay's RPLS record (replay_vtable): its turns' records after its
/// own.
impl DataIO for TheReplay {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.replay.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		Replay::delete_this(cx.gs, flags)
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		Replay::write(cx.gs, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		Replay::read(cx.gs, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		Replay::record_size(cx.gs)
	}
}

/// A turn's RPLT record (replay_turn_vtable): its entries' records after
/// its own.
impl DataIO for ReplayTurnRef {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.replay_turns[*self].io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		ReplayTurn::delete_this(cx.gs, *self, flags)
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		ReplayTurn::write(cx.gs, *self, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		ReplayTurn::read(cx.gs, *self, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		ReplayTurn::record_size(cx.gs, *self)
	}
}

/// An entry's RPLE record (replay_entry_vtable): its fields and its text.
impl DataIO for ReplayEntryRef {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.replay_entries[*self].io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		ReplayEntry::delete_this(cx.gs, *self, flags)
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		ReplayEntry::write(cx.gs, *self, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		ReplayEntry::read(cx.gs, *self, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		ReplayEntry::record_size(cx.gs, *self)
	}
}

/// The campaign record's CMRC records (campaign_record_vtable): its two
/// blocks, then its entries' records.
impl DataIO for TheCampaignRecord {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.campaign_record.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		cx.gs.campaign_record.delete_this(flags)
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		cx.gs.campaign_record.write(bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		cx.gs.campaign_record.read(bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		cx.gs.campaign_record.record_size()
	}
}

/// A campaign's GMRC records (campaign_entry_vtable): its three blocks.
impl DataIO for CampaignEntryAt {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.campaign_record.entries.first[self.0].io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
		cx.gs.campaign_record.entries.first[self.0].delete_this(flags)
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		cx.gs.campaign_record.entries.first[self.0].write(bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		cx.gs.campaign_record.entries.first[self.0].read(bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		cx.gs.campaign_record.entries.first[self.0].record_size()
	}
}
