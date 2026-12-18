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
	BitmapAt, BuildingInfo, BuildingInfoOf, Citizen, CitizenRef, City, CityPlague, CityPlagueOf,
	CityRef, PopulationData, PopulationDataOf,
};
use crate::engine::dataio::{DataIO, DataIOBase, Transfer, delete_object};
use crate::game::{DateAt, Game, GameDate, PlagueInfo, TheGame, ThePlagueInfo};
use crate::hall_of_fame::{GameRecordAt, TheCampaignRecord};
use crate::map::tile::{tile_read, tile_record_size, tile_write};
use crate::map::{Civ3World, Continent, ContinentRef, TheMap, Tile, TileRef};
use crate::net::civ3_peer::{Civ3Peer, TheCiv3Peer};
use crate::net::net_queue::{NetQueue, TheNetQueue};
use crate::palace::PalaceAt;
use crate::player::{CultureOf, Espionage, EspionageOf, Leader, PlayerAt};
use crate::replay::{
	ReplayEvent, ReplayEventRef, ReplaySystem, ReplayTurn, ReplayTurnRef, TheReplay,
};
use crate::scenario::{Scenario, TheScenario};
use crate::score::{Histograph, TheHistory};
use crate::state::{Cx, GameState};
use crate::tile::{AIRBASE_BLOCK, MAP_BUILDING_BLOCK, MapBuildingRef};
use crate::tutorial::TheTutorial;
use crate::ui::screens::screen_statics::tutorial_delete;
use crate::unit::{IdList, ProtectorIdsOf, Unit, UnitRef};

impl Espionage {
	/// espionage_vtable's slot 0x14, pure in the base; the diplomat's and
	/// the spy's classes give it.
	pub fn is_available(gs: &GameState, player: i32, slot: i32) -> u8 {
		let leader = &gs.players[player as usize];
		let record = if slot == 0 {
			&leader.diplomat_espionage
		} else {
			&leader.spy_espionage
		};
		let table = record.io.vtable;
		let can = if table == vtable!(DIPLOMAT_VTABLE) {
			Espionage::diplomat_is_available(gs, player, slot)
		} else if table == vtable!(SPY_VTABLE) {
			Espionage::spy_is_available(gs, player, slot)
		} else {
			vtable_purecall_trap(
				"espionage_vtable",
				Espionage::IS_AVAILABLE_SLOT,
				"_purecall",
			)
		};
		u8::from(can)
	}
}

/// A city's CITY record (city_vtable, and city_base_vtable while only the
/// base is made): the base's write, read and size, each class's slot 0.
impl DataIO for CityRef {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.cities[*self].io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, free: bool) {
		if self.dataio_class(cx) == vtable!(CITY_VTABLE) {
			City::delete_this(cx, *self, free)
		} else {
			City::delete_this_base(cx, *self, free)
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

/// A city's buildings' record (building_info_vtable).
impl DataIO for BuildingInfoOf {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.cities[self.0].buildings.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, _free: bool) {
		cx.gs.cities[self.0].buildings.delete_this()
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		BuildingInfo::write(cx, self.0, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		BuildingInfo::read(cx, self.0, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		BuildingInfo::record_size(cx.gs, self.0)
	}
}

/// A city's POPD record (population_data_vtable).
impl DataIO for PopulationDataOf {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.cities[self.0].population.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, _free: bool) {
		cx.gs.cities[self.0].population.delete_this()
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		PopulationData::write(cx.gs, self.0, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		PopulationData::read(cx.gs, self.0, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		PopulationData::record_size(cx.gs, self.0)
	}
}

/// A city's BITM records (bitmap_vtable): the base's write and read of
/// their one block.
impl DataIO for BitmapAt {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		match *self {
			BitmapAt::Improvements(city) => &mut cx.gs.cities[city].improvements.io,
			BitmapAt::ImprovementsToo(city) => &mut cx.gs.cities[city].improvements_too.io,
		}
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, _free: bool) {
		delete_object(self, cx)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		self.io(cx).block_record_size()
	}
}

/// A city's CTPG record (city_plague_vtable).
impl DataIO for CityPlagueOf {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.cities[self.0].plague.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, _free: bool) {
		delete_object(self, cx)
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		CityPlague::write(cx.gs, self.0, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		CityPlague::read(cx.gs, self.0, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		CityPlague::record_size(cx.gs, self.0)
	}
}

/// A citizen's record (citizen_vtable): the base's write and read of its
/// one block.
impl DataIO for CitizenRef {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.citizens[*self].io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, free: bool) {
		Citizen::delete_this(cx.gs, *self, free)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		self.io(cx).block_record_size()
	}
}

/// A date's DATE record (game_date_vtable).
impl DataIO for DateAt {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		match *self {
			DateAt::Game => &mut cx.gs.game.date.io,
			DateAt::PlagueStart => &mut cx.gs.game.plague.start.io,
			DateAt::PlagueChecked => &mut cx.gs.game.plague.checked.io,
			DateAt::Founded(city) => &mut cx.gs.cities[city].founded.io,
		}
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, _free: bool) {
		delete_object(self, cx)
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		GameDate::write(cx.gs, *self, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		GameDate::read(cx.gs, *self, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		GameDate::record_size(cx.gs, *self)
	}
}

/// The game's GAME record (game_vtable, and game_base_vtable while only
/// the base is made): the base's write, read and size, each class's slot
/// 0.
impl DataIO for TheGame {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.game.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, _free: bool) {
		if self.dataio_class(cx) == vtable!(GAME_VTABLE) {
			cx.gs.game.delete_this()
		} else {
			cx.gs.game.delete_this_base()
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

/// The game's plague's PLGI record (plague_info_vtable).
impl DataIO for ThePlagueInfo {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.game.plague.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, _free: bool) {
		cx.gs.game.plague.delete_this()
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		PlagueInfo::write(cx, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		PlagueInfo::read(cx, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		PlagueInfo::record_size(cx.gs)
	}
}

/// The history's HIST record (histograph_vtable).
impl DataIO for TheHistory {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.history.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, _free: bool) {
		cx.gs.history.delete_this()
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		Histograph::write(cx.gs, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		Histograph::read(cx.gs, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		Histograph::record_size(cx.gs)
	}
}

/// The multiplayer object's PEER record (civ3_peer_vtable): the base's
/// write of its one block. Its read is Civ3Peer::read_file, which the
/// original's slot hands the record's bytes as its FILE*: they are the
/// bytes the base's read reads.
impl DataIO for TheCiv3Peer {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.mp_peer.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, _free: bool) {
		cx.gs.mp_peer.destruct()
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		Civ3Peer::read_file(cx, bytes) as u32
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		self.io(cx).block_record_size()
	}
}

/// The multiplayer object's queue's NETQ record (net_queue_vtable).
impl DataIO for TheNetQueue {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.mp_peer.queue.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, _free: bool) {
		cx.gs.mp_peer.queue.delete_queue()
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		NetQueue::write_data(cx.gs, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		cx.gs.mp_peer.queue.read_data(bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		NetQueue::total_data_size(cx.gs)
	}
}

/// A palace's PALV record (palace_vtable): the base's write and read of
/// its one block.
impl DataIO for PalaceAt {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.palaces[self.0 as usize].io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, _free: bool) {
		delete_object(self, cx)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		self.io(cx).block_record_size()
	}
}

/// A player's LEAD record (leader_vtable, and leader_base_vtable while
/// only the base is made): the base's write, read and size, each class's
/// slot 0.
impl DataIO for PlayerAt {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.players[self.0 as usize].io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, _free: bool) {
		if self.dataio_class(cx) == vtable!(LEADER_VTABLE) {
			cx.gs.players[self.0 as usize].delete_this()
		} else {
			cx.gs.players[self.0 as usize].delete_this_base()
		}
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		Leader::write(cx, self.0, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		Leader::read(cx, self.0, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		Leader::record_size(cx, self.0)
	}
}

/// A player's CULT record (culture_vtable): the base's write and read of
/// its one block.
impl DataIO for CultureOf {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.players[self.0 as usize].culture.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, _free: bool) {
		cx.gs.players[self.0 as usize].culture.delete_this()
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		self.io(cx).block_record_size()
	}
}

/// A player's ESPN records (espionage_vtable; the diplomat's
/// diplomat_vtable and the spy's spy_vtable add only their slot
/// 0x14): the base's write and read of their one block.
impl DataIO for EspionageOf {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.players[self.player as usize]
			.espionage_record(self.slot)
			.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, _free: bool) {
		cx.gs.players[self.player as usize]
			.espionage_record(self.slot)
			.delete_this()
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		self.io(cx).block_record_size()
	}
}

/// The tutorial's TUTR record (civ3_tutorial_vtable): the base's write and read
/// of its one block.
impl DataIO for TheTutorial {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.tutorial.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, _free: bool) {
		tutorial_delete(cx)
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
	fn delete_this(&mut self, cx: &mut Cx<'_>, free: bool) {
		if self.dataio_class(cx) == vtable!(UNIT_VTABLE) {
			Unit::delete_this(cx, *self, free)
		} else {
			Unit::delete_this_base(cx, *self, free)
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

/// A unit's IDLS record (id_list_vtable).
impl DataIO for ProtectorIdsOf {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.units[self.0].protectors.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, _free: bool) {
		cx.gs.units[self.0].protectors.delete_this()
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		IdList::write(cx.gs, self.0, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		IdList::read(cx.gs, self.0, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		IdList::record_size(cx.gs, self.0)
	}
}

/// A tile's TILE records (tile_dataio_vtable): the tile's base's fields and
/// its own, its record's methods taking the tile from it.
impl DataIO for TileRef {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.tiles[*self].io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, free: bool) {
		Tile::io_delete_this(cx, *self, free)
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
	fn delete_this(&mut self, cx: &mut Cx<'_>, free: bool) {
		Continent::delete(cx.gs, *self, free)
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
	fn delete_this(&mut self, cx: &mut Cx<'_>, free: bool) {
		delete_object(self, cx);
		if free {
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
		let airbase = table == vtable!(AIRFIELD_VTABLE);
		if !airbase
			&& table != vtable!(COLONY_VTABLE)
			&& table != vtable!(OUTPOST_VTABLE)
			&& table != vtable!(RADAR_TOWER_VTABLE)
			&& table != vtable!(VICTORY_LOCATION_VTABLE)
		{
			return false;
		}
		let building = &mut cx.gs.map_buildings[*self];
		if airbase {
			transfer.block(building, &AIRBASE_BLOCK);
			return true;
		}
		// The others' fields end at 16 whatever the record's size.
		let fields = MAP_BUILDING_BLOCK.size() as usize;
		match transfer {
			Transfer::Write(payload) => {
				payload.fill(0);
				let n = payload.len().min(fields);
				Transfer::Write(&mut payload[..n]).block(building, &MAP_BUILDING_BLOCK);
			}
			Transfer::Read(payload) => {
				let n = payload.len().min(fields);
				Transfer::Read(&payload[..n]).block(building, &MAP_BUILDING_BLOCK);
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
	fn delete_this(&mut self, cx: &mut Cx<'_>, _free: bool) {
		Civ3World::world_delete_this(cx)
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		Civ3World::write_data(cx, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		Civ3World::read_data(cx, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		Civ3World::total_data_size(cx)
	}
}

/// The scenario's "BIC " record: the BIQ data's (scenario_base_vtable,
/// 0x0066a654) or the whole object's (scenario_vtable, 0x0066a63c), which
/// share all but slot 0.
impl DataIO for TheScenario {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.scenario.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, _free: bool) {
		if self.dataio_class(cx) == vtable!(SCENARIO_VTABLE) {
			Scenario::delete_this(cx)
		} else {
			Scenario::base_delete_this(cx)
		}
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		Scenario::write_data(cx, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		Scenario::read_data(cx, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		Scenario::total_data_size(cx)
	}
}

/// The replay's RPLS record (replay_system_vtable): its turns' records after its
/// own.
impl DataIO for TheReplay {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.replay.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, _free: bool) {
		ReplaySystem::delete_this(cx.gs)
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		ReplaySystem::write_data(cx.gs, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		ReplaySystem::read_data(cx.gs, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		ReplaySystem::total_data_size(cx.gs)
	}
}

/// A turn's RPLT record (replay_turn_vtable): its entries' records after
/// its own.
impl DataIO for ReplayTurnRef {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.replay_turns[*self].io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, free: bool) {
		ReplayTurn::delete_this(cx.gs, *self, free)
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		ReplayTurn::write_data(cx.gs, *self, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		ReplayTurn::read_data(cx.gs, *self, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		ReplayTurn::total_data_size(cx.gs, *self)
	}
}

/// An entry's RPLE record (replay_event_vtable): its fields and its text.
impl DataIO for ReplayEventRef {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.replay_entries[*self].io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, free: bool) {
		ReplayEvent::delete_this(cx.gs, *self, free)
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		ReplayEvent::write_data(cx.gs, *self, bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		ReplayEvent::read_data(cx.gs, *self, bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		ReplayEvent::total_data_size(cx.gs, *self)
	}
}

/// The campaign record's CMRC records (campaign_record_vtable): its two
/// blocks, then its entries' records.
impl DataIO for TheCampaignRecord {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.campaign_record.io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, _free: bool) {
		cx.gs.campaign_record.delete_this()
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		cx.gs.campaign_record.write_data(bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		cx.gs.campaign_record.read_data(bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		cx.gs.campaign_record.total_data_size()
	}
}

/// A campaign's GMRC records (game_record_vtable): its three blocks.
impl DataIO for GameRecordAt {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut cx.gs.campaign_record.entries.first[self.0].io
	}
	fn delete_this(&mut self, cx: &mut Cx<'_>, _free: bool) {
		cx.gs.campaign_record.entries.first[self.0].delete_this()
	}
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		cx.gs.campaign_record.entries.first[self.0].write_data(bytes)
	}
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		cx.gs.campaign_record.entries.first[self.0].read_data(bytes)
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		cx.gs.campaign_record.entries.first[self.0].total_data_size()
	}
}
