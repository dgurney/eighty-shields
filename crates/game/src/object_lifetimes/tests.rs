//! Tests object construction, mutations, and record bounds against the expected
//! output in `expected.txt` (start-up statics followed by game objects),
//! checking each block bound against the field where its record's range starts
//! or ends.

use std::fmt::Write;

use civ3_base::layout::OriginalLayout;
use civ3_base::{Vtable, original_offset, vtable};
use civ3_engine::state::EngineState;

use super::*;
use crate::city::{City, PopulationData};
use crate::engine::dataio::{BlockBound, DataIOBase};
use crate::game_statics::{self, remark_parse_command_line};
use crate::list_classes::PLAYER_HASH_VTABLE;
use crate::map::tile::{tile_record_size, tile_write};
use crate::map::{Tile, TileRef};
use crate::net::net_queue::NetQueue;
use crate::palace::Palace;
use crate::player::Leader;
use crate::player::{Culture, Espionage, PlayerHash, TechQueue};
use crate::state::GameState;
use crate::testing::Headless;
use crate::tile::MapBuilding;
use crate::trash_array::TrashArray;
use crate::unit::{IdList, Unit};

fn vt(v: Vtable) -> u32 {
	v.address()
}

/// The record's base and whether its block's bounds name `first` and `last`.
fn io(
	out: &mut String,
	name: &str,
	d: &DataIOBase,
	first: Option<BlockBound>,
	last: Option<BlockBound>,
) {
	let at = |bound: Option<BlockBound>, field: Option<BlockBound>| match bound {
		None => "none",
		Some(b) if Some(b) == field => "ok",
		Some(_) => "other",
	};
	writeln!(
		out,
		"{name}.io={:08x} {:08x} {} {} {} {}",
		vt(d.vtable),
		d.fourcc,
		d.size,
		d.reserved,
		at(d.block_begin, first),
		at(d.block_end, last)
	)
	.unwrap();
}

fn bound(place: BlockBound, offset: u32) -> Option<BlockBound> {
	Some(member_place(place, offset))
}

fn bytes(out: &mut String, name: &str, b: &[u8]) {
	write!(out, "{name}=").unwrap();
	for x in b {
		write!(out, "{x:02x}").unwrap();
	}
	writeln!(out).unwrap();
}

fn tile_line(out: &mut String, gs: &GameState, name: &str, tile: TileRef) {
	let tile_data = &gs.tiles[tile];
	writeln!(
		out,
		"{name}={:08x} r{} t{} res{} u{} a{} of{:08x} bt{} c{} b{} l{} v{} vl{} u24{} f{:08x},{:08x},{:08x} u34{} sh{}",
		vt(tile_data.vtable),
		tile_data.rivers,
		tile_data.territory,
		tile_data.resource,
		tile_data.stack_index,
		tile_data.art_vert,
		tile_data.old_flags,
		tile_data.barbarian_camp_id,
		tile_data.city_index,
		tile_data.satellite_index,
		tile_data.continent,
		tile_data.version,
		tile_data.victory_location,
		tile_data.ruins,
		tile_data.flags[0],
		tile_data.flags[1],
		tile_data.flags[2],
		tile_data.volcano_state,
		tile_data.shake
	)
	.unwrap();
	writeln!(
		out,
		"{name}.own=e{:08x} v{:08x},{:08x},{:08x} sm{:08x} ca{} cc0={} so0={} rec{:08x} rad{:08x} eff{}",
		tile_data.explored,
		tile_data.visible[0],
		tile_data.visible[1],
		tile_data.visible[2],
		tile_data.sight_mask,
		tile_data.city_area,
		tile_data.connected_city[0],
		tile_data.seen_overlays[0],
		tile_data.visible_by_recon,
		tile_data.radar_cover,
		u8::from(tile_data.effect.is_some())
	)
	.unwrap();
	let place = place_of(tile);
	io(
		out,
		name,
		&tile_data.io,
		bound(place, original_offset!(Tile, "explored")),
		bound(place, original_offset!(Tile, "radar_cover")),
	);
}

fn list_line<H: crate::trash_array::ListItem>(out: &mut String, name: &str, l: &TrashArray<H>) {
	writeln!(
		out,
		"{name}={:08x} {} {} {} {} {}",
		vt(l.vtable),
		u8::from(l.slots.is_some()),
		l.free_head,
		l.free_count,
		l.last,
		l.capacity
	)
	.unwrap();
}

fn queue_line(out: &mut String, queue: &NetQueue) {
	write!(out, "queue=").unwrap();
	let mut node = queue.head;
	while let Some(n) = node {
		let m = queue.nodes[n].message.as_deref().unwrap();
		let field = |at: usize| u32::from_le_bytes(m[at..at + 4].try_into().unwrap());
		write!(
			out,
			"({},{},{},{})",
			field(0x28),
			field(0x2c),
			field(0x04),
			field(0x10) as i32
		)
		.unwrap();
		node = queue.nodes[n].next;
	}
	writeln!(out).unwrap();
}

fn message(due: u32, time: u32, kind: u32, from: i32) -> Vec<u8> {
	let mut m = vec![0u8; 0x30];
	m[0..4].copy_from_slice(&0x30u32.to_le_bytes());
	m[0x04..0x08].copy_from_slice(&kind.to_le_bytes());
	m[0x10..0x14].copy_from_slice(&from.to_le_bytes());
	m[0x28..0x2c].copy_from_slice(&due.to_le_bytes());
	m[0x2c..0x30].copy_from_slice(&time.to_le_bytes());
	m
}

#[test]
fn object_lifetimes_match_expected() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let mut ui = Headless::default();
	let mut out = String::new();
	let gs = &mut *gs;

	// The statics, in the start-up's order.
	game_statics::save_guid_initialize(gs);
	game_statics::city_list_initialize(gs);
	game_statics::colony_list_initialize(gs);
	game_statics::airbase_list_initialize(gs);
	game_statics::radar_tower_list_initialize(gs);
	game_statics::outpost_list_initialize(gs);
	game_statics::victory_location_list_initialize(gs);
	game_statics::unit_list_initialize(gs);
	game_statics::tile_units_initialize(gs);
	game_statics::history_initialize(gs);
	game_statics::palaces_initialize(gs);
	game_statics::remark_groups_initialize(gs);
	game_statics::deferred_deletions_initialize(gs);
	game_statics::dummy_tile_initialize(gs);

	let dummy = gs.dummy_tile;
	tile_line(&mut out, gs, "dummy", dummy);
	for k in [0usize, 31] {
		let name = format!("palace{k}");
		let size = <Palace as OriginalLayout>::LAYOUT.size;
		let place = global_place(civ3_base::symbols::globals::PALACES + k as u32 * size);
		io(
			&mut out,
			&name,
			&gs.palaces[k].io,
			bound(place, original_offset!(Palace, "achievements")),
			bound(place, original_offset!(Palace, "levels_to_build")),
		);
		writeln!(
			out,
			"{name}.levels_to_build={}",
			gs.palaces[k].levels_to_build
		)
		.unwrap();
	}
	io(&mut out, "history", &gs.history.io, None, None);
	let h = &gs.history;
	writeln!(
		out,
		"history={} {} {}",
		h.turn_count,
		h.players,
		u8::from(h.first.is_some())
	)
	.unwrap();
	list_line(&mut out, "city_list", &gs.city_list);
	list_line(&mut out, "colony_list", &gs.colony_list);
	list_line(&mut out, "airbase_list", &gs.airbase_list);
	list_line(&mut out, "radar_tower_list", &gs.radar_tower_list);
	list_line(&mut out, "outpost_list", &gs.outpost_list);
	list_line(&mut out, "victory_location_list", &gs.victory_location_list);
	list_line(&mut out, "unit_list", &gs.unit_list);
	list_line(&mut out, "deferred", &gs.deferred_deletions);
	let tu = &gs.tile_units;
	writeln!(
		out,
		"tile_units={:08x} {} {} {} {} {}",
		vt(tu.vtable),
		u8::from(tu.slots.is_some()),
		tu.free_head,
		tu.free_count,
		tu.last,
		tu.capacity
	)
	.unwrap();
	writeln!(out, "tile_units.no_unit={}", tu.no_unit).unwrap();
	bytes(&mut out, "save_guid", &gs.save_guid);
	writeln!(
		out,
		"remarks={} {:x}",
		gs.remarks_on, gs.remark_groups_enabled
	)
	.unwrap();

	// A tile and its flags.
	let tile_ref = gs.tiles.insert(Tile::default());
	Tile::construct(gs, tile_ref);
	tile_line(&mut out, gs, "tile", tile_ref);
	let cx = &mut Cx {
		gs,
		es: &mut es,
		ui: &mut ui,
	};
	for w in [7u32, 6, 5, 4, 3, 11, 2, 16, 1, 8, 9] {
		Tile::add_overlay(cx, tile_ref, w);
		let tile = &cx.gs.tiles[tile_ref];
		writeln!(
			out,
			"add{w}={:08x},{:08x},{:08x} bt{} u24{}",
			tile.flags[0], tile.flags[1], tile.flags[2], tile.barbarian_camp_id, tile.ruins
		)
		.unwrap();
	}
	write!(out, "has=").unwrap();
	for w in 0..19 {
		write!(
			out,
			"{}",
			u8::from(cx.gs.tiles[tile_ref].has_overlay(cx.gs, w))
		)
		.unwrap();
	}
	writeln!(out).unwrap();
	for w in [7u32, 2, 11, 0] {
		Tile::remove_overlay(cx, tile_ref, w);
		let tile = &cx.gs.tiles[tile_ref];
		writeln!(
			out,
			"remove{w}={:08x},{:08x},{:08x} bt{} b{}",
			tile.flags[0],
			tile.flags[1],
			tile.flags[2],
			tile.barbarian_camp_id,
			tile.satellite_index
		)
		.unwrap();
	}
	cx.gs.tiles[tile_ref].rivers = 1;
	for r#type in [
		Tile::DESERT,
		Tile::FOREST,
		Tile::SEA,
		Tile::FLOOD_PLAIN,
		Tile::HILLS,
		Tile::ANY,
	] {
		Tile::change_terrain(cx, tile_ref, r#type, -1, -1);
		let tile = &cx.gs.tiles[tile_ref];
		writeln!(
			out,
			"terrain{}={:08x} type{} base{}",
			r#type,
			tile.flags[1],
			tile.terrain_type(),
			tile.base_terrain()
		)
		.unwrap();
	}
	Tile::add_rivers(cx, tile_ref, 6);
	writeln!(
		out,
		"add_rivers={} {:08x}",
		cx.gs.tiles[tile_ref].rivers, cx.gs.tiles[tile_ref].flags[1]
	)
	.unwrap();
	Tile::clear_rivers(cx, tile_ref, 7);
	let tile = &cx.gs.tiles[tile_ref];
	writeln!(
		out,
		"clear_rivers={} {:08x} {:08x}",
		tile.rivers, tile.flags[1], tile.flags[2]
	)
	.unwrap();
	cx.gs.tiles[tile_ref].seen_overlays[3] = 0x5a;
	let tile = &cx.gs.tiles[tile_ref];
	writeln!(
		out,
		"overlays={:08x} {:08x} {:08x}",
		tile.overlays(0),
		tile.overlays(3),
		tile.overlays(4)
	)
	.unwrap();
	cx.gs.tiles[tile_ref].visible[1] = 1 << 3;
	writeln!(
		out,
		"overlays_seen={:08x}",
		cx.gs.tiles[tile_ref].overlays(3)
	)
	.unwrap();
	for old_format in [false, true] {
		for old in [0xE1F5_BF12u32, 0x0000_B000, 0x0000_A000, 0x0000_9000] {
			let tile = &mut cx.gs.tiles[tile_ref];
			tile.version = 3;
			tile.volcano_state = 9;
			tile.old_flags = old;
			Tile::convert_old_bit_data(cx, tile_ref, old_format);
			let tile = &cx.gs.tiles[tile_ref];
			writeln!(
				out,
				"upgrade{}_{old:08x}={:08x},{:08x},{:08x} v{} u34{}",
				u8::from(old_format),
				tile.flags[0],
				tile.flags[1],
				tile.flags[2],
				tile.version,
				tile.volcano_state
			)
			.unwrap();
		}
	}
	writeln!(out, "record_size={}", tile_record_size(cx.gs, tile_ref)).unwrap();
	let mut record = [0u8; 0x200];
	let written = tile_write(cx.gs, tile_ref, &mut record);
	bytes(&mut out, "tile_write", &record[..written as usize]);
	let place = place_of(tile_ref);
	io(
		&mut out,
		"tile_after_write",
		&cx.gs.tiles[tile_ref].io,
		bound(place, original_offset!(Tile, "explored")),
		bound(place, original_offset!(Tile, "radar_cover")),
	);
	Tile::reset(cx, tile_ref, Tile::GRASSLAND);
	tile_line(&mut out, cx.gs, "reset", tile_ref);
	let gs = &mut *cx.gs;

	// The map's buildings.
	type MakeBuilding = fn(&mut GameState, crate::tile::MapBuildingRef);
	let makers: [(&str, MakeBuilding); 5] = [
		("colony", crate::map::map_life::colony_construct),
		("airfield", crate::map::map_life::airfield_construct),
		("outpost", crate::map::map_life::outpost_construct),
		("radar_tower", crate::map::map_life::radar_tower_construct),
		(
			"victory_location",
			crate::map::map_life::victory_location_construct,
		),
	];
	for (name, make) in makers {
		let b = gs.map_buildings.insert(MapBuilding::default());
		make(gs, b);
		let m = &gs.map_buildings[b];
		writeln!(
			out,
			"{name}={:08x} {:08x} {} {:08x} {:08x} {:08x} {}",
			vt(m.io.vtable),
			vt(m.item_vtable),
			m.id,
			m.x_word,
			m.y_word,
			m.owner_word,
			m.airlifted
		)
		.unwrap();
		let last = if m.io.vtable == vtable!(AIRFIELD_VTABLE) {
			original_offset!(MapBuilding, "airlifted")
		} else {
			original_offset!(MapBuilding, "owner_word")
		};
		io(
			&mut out,
			name,
			&m.io,
			bound(place_of(b), original_offset!(MapBuilding, "id")),
			bound(place_of(b), last),
		);
	}

	// A citizen and a city's records.
	let c = gs.citizens.insert(Citizen::default());
	gs.citizens[c] = Citizen::new(c);
	let z = &gs.citizens[c];
	writeln!(
		out,
		"citizen={:08x} {:08x} {} {} {} {} {} {} {} {} {} {} {} {}",
		vt(z.io.vtable),
		vt(z.list_item.vtable),
		z.status,
		z.tile,
		z.tip.data()[0],
		z.mood,
		z.head_variant,
		z.race_turn,
		z.city_id,
		z.index,
		z.worker_type,
		z.race,
		z.owner_race,
		z.owner_turn
	)
	.unwrap();
	io(
		&mut out,
		"citizen",
		&z.io,
		bound(place_of(c), original_offset!(Citizen, "status")),
		bound(place_of(c), original_offset!(Citizen, "owner_turn")),
	);
	let city = gs.cities.insert(City::default());
	gs.cities[city].population = PopulationData::new();
	let pop = &gs.cities[city].population;
	writeln!(out, "population={} {}", pop.specialists, pop.size).unwrap();
	let pop_place = member_place(place_of(city), original_offset!(City, "population"));
	let (first, last) = (
		bound(pop_place, original_offset!(PopulationData, "specialists")),
		bound(pop_place, original_offset!(PopulationData, "size")),
	);
	io(&mut out, "population", &pop.io, first, last);
	gs.cities[city].population.specialists = 2;
	gs.cities[city].population.size = 7;
	writeln!(
		out,
		"population.record_size={}",
		PopulationData::record_size(gs, city)
	)
	.unwrap();
	let mut pop_record = [0u8; 0x20];
	let n = PopulationData::write(gs, city, &mut pop_record);
	bytes(&mut out, "population_write", &pop_record[..n as usize]);
	io(
		&mut out,
		"population_after",
		&gs.cities[city].population.io,
		first,
		last,
	);
	gs.scenario.building_count = 3;
	let buildings_place = member_place(place_of(city), original_offset!(City, "buildings"));
	gs.cities[city].buildings = crate::city::BuildingInfo::new(gs, buildings_place);
	let b = &gs.cities[city].buildings;
	write!(out, "buildings={}", b.count).unwrap();
	for e in b.entries.as_deref().unwrap() {
		write!(out, " ({},{},{})", e.year, e.civ, e.culture).unwrap();
	}
	writeln!(out).unwrap();
	let count = bound(
		buildings_place,
		original_offset!(crate::city::BuildingInfo, "count"),
	);
	io(&mut out, "buildings", &b.io, count, count);
	writeln!(
		out,
		"buildings.record_size={}",
		crate::city::BuildingInfo::record_size(gs, city)
	)
	.unwrap();
	let b = &mut gs.cities[city].buildings;
	b.resize(0);
	writeln!(
		out,
		"buildings.resize0={} {}",
		b.count,
		u8::from(b.entries.is_some())
	)
	.unwrap();
	gs.scenario.building_count = 0;

	// A unit's protectors.
	let unit = gs.units.insert(Unit::default());
	gs.units[unit].protectors = IdList::new();
	fn protector_line(out: &mut String, e: &IdList, name: &str) {
		write!(out, "{name}={} {} [", e.list_header, e.count).unwrap();
		for id in e.ids.items() {
			write!(out, "{id},").unwrap();
		}
		writeln!(out, "] any{}", u8::from(e.any_valid())).unwrap();
	}
	protector_line(&mut out, &gs.units[unit].protectors, "protectors");
	io(
		&mut out,
		"protectors",
		&gs.units[unit].protectors.io,
		None,
		None,
	);
	let e = &mut gs.units[unit].protectors;
	let added = (e.add_id(5), e.add_id(7), e.add_id(5));
	writeln!(
		out,
		"add={} {} {}",
		u8::from(added.0),
		u8::from(added.1),
		u8::from(added.2)
	)
	.unwrap();
	protector_line(&mut out, &gs.units[unit].protectors, "protectors_added");
	for id in 100..110 {
		gs.units[unit].protectors.add_id(id);
	}
	protector_line(&mut out, &gs.units[unit].protectors, "protectors_grown");
	let e = &mut gs.units[unit].protectors;
	let mut cursor = 0;
	write!(out, "next=").unwrap();
	let mut id = e.next_id(&mut cursor, true);
	while id != -1 {
		write!(out, "{id}@{cursor},").unwrap();
		id = e.next_id(&mut cursor, false);
	}
	writeln!(out, " end@{cursor}").unwrap();
	writeln!(
		out,
		"protectors.record_size={}",
		IdList::record_size(gs, unit)
	)
	.unwrap();
	let mut e_record = [0u8; 0x80];
	let n = IdList::write(gs, unit, &mut e_record);
	bytes(&mut out, "protectors_write", &e_record[..n as usize]);
	gs.units[unit].protectors.clear_all();
	protector_line(&mut out, &gs.units[unit].protectors, "protectors_reset");

	// A player's records and arrays.
	let place = frame_place();
	let cu = Culture::new(place);
	writeln!(
		out,
		"culture={} {} {} {}",
		cu.level, cu.total, cu.per_turn, cu.owner
	)
	.unwrap();
	io(
		&mut out,
		"culture",
		&cu.io,
		bound(place, original_offset!(Culture, "level")),
		bound(place, original_offset!(Culture, "owner")),
	);
	for (name, esp) in [
		("diplomat", Espionage::new_diplomat(place)),
		("spy", Espionage::new_spy(place)),
	] {
		writeln!(out, "{name}={} {}", esp.owner, esp.kind).unwrap();
		io(
			&mut out,
			name,
			&esp.io,
			bound(place, original_offset!(Espionage, "owner")),
			bound(place, original_offset!(Espionage, "cost")),
		);
	}
	let ring = TechQueue::new();
	writeln!(
		out,
		"ring={:08x} {} {} {}",
		vt(ring.vtable),
		ring.changed,
		ring.start,
		ring.count
	)
	.unwrap();
	let mut hash = PlayerHash::new_base();
	hash.vtable = PLAYER_HASH_VTABLE;
	writeln!(
		out,
		"hash={:08x} {} {} {} {}",
		vt(hash.vtable),
		hash.count,
		hash.bucket_count,
		hash.mask,
		u8::from(hash.buckets.is_some())
	)
	.unwrap();
	for (count, buckets) in [(40, 64), (33, 64), (7, 128), (8, 128), (200, 300)] {
		hash.count = count;
		hash.bucket_count = buckets;
		writeln!(
			out,
			"hash{count}_{buckets}={} {} {}",
			u8::from(hash.too_full()),
			u8::from(hash.too_sparse()),
			hash.bucket_for(-3)
		)
		.unwrap();
	}
	gs.scenario.building_count = 2;
	gs.scenario.unit_type_count = 3;
	gs.scenario.rules.spaceship_part_count = 2;
	gs.scenario.resource_count = 1;
	Leader::allocate_arrays(gs, 2);
	let leader = &gs.players[2];
	writeln!(
		out,
		"arrays={} {} {} {} {} {} {}",
		leader.arrays_allocated,
		leader.building_counts.as_ref().unwrap()[0],
		leader.small_wonder_cities.as_ref().unwrap()[1],
		leader.unit_type_counts.as_ref().unwrap()[2],
		leader.spaceship_parts.as_ref().unwrap()[1],
		leader.resource_trades.as_ref().unwrap()[2],
		leader.resource_trades.as_ref().unwrap()[95]
	)
	.unwrap();
	bytes(&mut out, "trades", leader.resource_trades.as_ref().unwrap());
	Leader::clear_arrays(gs, 2);
	let leader = &mut gs.players[2];
	writeln!(
		out,
		"cleared={} {} {} {}",
		leader.small_wonder_cities.as_ref().unwrap()[0],
		leader.small_wonder_cities.as_ref().unwrap()[1],
		leader.resource_trades.as_ref().unwrap()[2],
		leader.spare_resources.as_ref().unwrap()[0]
	)
	.unwrap();
	leader.allocate_landmass_arrays(3);
	writeln!(
		out,
		"landmass={} {}",
		leader.landmass_count,
		u8::from(leader.target_city_by_landmass.is_some())
	)
	.unwrap();
	leader.free_arrays();
	leader.free_landmass_arrays();
	writeln!(
		out,
		"freed={} {} {}",
		leader.arrays_allocated,
		leader.landmass_count,
		u8::from(leader.building_counts.is_some())
	)
	.unwrap();

	// The network queue.
	gs.mp_peer.queue = NetQueue::new();
	io(&mut out, "queue", &gs.mp_peer.queue.io, None, None);
	for (due, time, kind, from) in [
		(5, 10, 0x0e, 1),
		(3, 4, 0x11, 2),
		(5, 9, 0x2e, 1),
		(5, 10, 0x0c, 2),
		(5, 10, 0x0e, 0),
		(7, 1, 0x20, 3),
		(5, 10, 0x0e, 3),
		(2, 50, 0x16, 1),
	] {
		gs.mp_peer.queue.add(message(due, time, kind, from));
		queue_line(&mut out, &gs.mp_peer.queue);
	}
	gs.mp_peer.turn_slice = 2;
	writeln!(out, "queue.record_size={}", NetQueue::total_data_size(gs)).unwrap();
	let mut q_record = [0u8; 0x200];
	let n = NetQueue::write_data(gs, &mut q_record);
	writeln!(
		out,
		"queue_write={n} count{}",
		u32::from_le_bytes(q_record[..4].try_into().unwrap())
	)
	.unwrap();
	let field = |m: &Option<Vec<u8>>, at: usize| {
		m.as_ref()
			.map_or(0, |m| u32::from_le_bytes(m[at..at + 4].try_into().unwrap()))
	};
	let taken = gs.mp_peer.queue.get(3);
	writeln!(out, "take3={}", field(&taken, 0x28)).unwrap();
	queue_line(&mut out, &gs.mp_peer.queue);
	let taken = gs.mp_peer.queue.get(5);
	writeln!(
		out,
		"take5={} {} {}",
		field(&taken, 0x28),
		field(&taken, 0x2c),
		field(&taken, 0x04)
	)
	.unwrap();
	queue_line(&mut out, &gs.mp_peer.queue);
	let mut r = NetQueue::new();
	writeln!(out, "read_bytes={}", r.read_data(&q_record)).unwrap();
	queue_line(&mut out, &r);

	// The remarks' switches.
	for line in [
		"/R2",
		"x /R3:mai",
		"/R1:MAIN /R9 /R2:main",
		"/R3:MAI /R2:Main2",
		"/R",
		"/R0:",
	] {
		gs.remark_groups_enabled = 0;
		gs.remarks_on = 0;
		remark_parse_command_line(gs, line.as_bytes());
		writeln!(
			out,
			"parse[{line}]={} {:x}",
			gs.remarks_on, gs.remark_groups_enabled
		)
		.unwrap();
	}

	let expected = include_str!("expected.txt");
	for (k, (got, want)) in out.lines().zip(expected.lines()).enumerate() {
		assert_eq!(got, want, "line {}", k + 1);
	}
	assert_eq!(out.lines().count(), expected.lines().count());
}

/// A citizen's and a tile's ends free them from their arenas; the
/// history's leaves the DataIO's vtable.
#[test]
fn deleting_destructors_free_their_objects() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let mut ui = Headless::default();
	{
		let cx = &mut Cx {
			gs: &mut gs,
			es: &mut es,
			ui: &mut ui,
		};
		let c = cx.gs.citizens.insert(Citizen::default());
		cx.gs.citizens[c] = Citizen::new(c);
		Citizen::delete_with(cx.gs, c, true);
		assert!(!cx.gs.citizens.contains(c));

		let tile = cx.gs.tiles.insert(Tile::default());
		Tile::construct(cx.gs, tile);
		Tile::io_delete_this(cx, tile, true);
		assert!(!cx.gs.tiles.contains(tile));
	}

	let mut h = crate::score::Histograph::new();
	h.destruct();
	assert_eq!(h.io.vtable, vtable!(DATAIO_VTABLE));
}

/// Where the original reads or writes past a buffer, the sensible
/// readings, as the departures record them.
#[test]
fn overruns_take_the_sensible_reading() {
	// Past a save's end: none, and zeros.
	assert!(save_tail(&[1, 2, 3], 5).is_empty());
	assert_eq!(save_load::<u32>(&[1, 2], 0), 0x0201);
	assert_eq!(save_block(&[1, 2, 3], 2, 3), [3, 0, 0]);
	// Blocks whose bytes wrap at 32 bits or pass the heap's limit: none.
	assert_eq!(heap_array::<i32>(0x4000_0000, 4), None);
	assert_eq!(heap_array::<i32>(u32::MAX, 4), None);
	assert_eq!(heap_array::<u8>(16, 1).map(|a| a.len()), Some(16));

	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let gs = &mut *gs;

	// A player's arrays shorter than the counts, or none: the clear stops at
	// their ends.
	gs.scenario.building_count = 1000;
	gs.scenario.unit_type_count = 1000;
	gs.scenario.rules.spaceship_part_count = 5;
	gs.scenario.resource_count = 7;
	gs.players[2].building_counts = Some(vec![5; 2]);
	gs.players[2].small_wonder_cities = Some(vec![5; 3]);
	Leader::clear_arrays(gs, 2);
	assert_eq!(gs.players[2].building_counts.as_deref(), Some(&[0, 0][..]));
	assert_eq!(
		gs.players[2].small_wonder_cities.as_deref(),
		Some(&[-1, -1, -1][..])
	);
	// A landmass count below 0: no arrays.
	gs.players[2].allocate_landmass_arrays(-1);
	assert_eq!(gs.players[2].landmass_count, -1);
	assert!(gs.players[2].target_city_by_landmass.is_none());

	// A city's buildings whose bytes wrap at 32 bits: no entries.
	let mut b = crate::city::BuildingInfo::default();
	b.resize(0x1555_5556);
	assert_eq!((b.count, b.entries.is_none()), (0x1555_5556, true));
	b.resize(i32::MIN);
	assert!(b.entries.is_none());

	// A tile's overlays for player 40 are player 8's.
	let tile = gs.tiles.insert(Tile::default());
	Tile::construct(gs, tile);
	gs.tiles[tile].seen_overlays[8] = 0x77;
	assert_eq!(gs.tiles[tile].overlays(40), 0x77);
	// A resource past the scenario's (which has none): none.
	gs.tiles[tile].resource = 3;
	assert_eq!(gs.tiles[tile].resource_visible_to(gs, 1), -1);
	// A territory past the players: no player at war.
	gs.tiles[tile].flags[Tile::OVERLAYS] = Tile::ROAD;
	gs.tiles[tile].territory = 40;
	gs.players[3].at_war = [1; 32];
	assert!(gs.tiles[tile].is_trade_road(gs, 3));
	gs.tiles[tile].territory = 4;
	assert!(!gs.tiles[tile].is_trade_road(gs, 3));

	// A city's tile in a scenario without TFRM records: its road wants no
	// tech. Its landmass past its owner's array, and an owner past the
	// players: not the landmass's city.
	game_statics::city_list_initialize(gs);
	let city = gs.cities.insert(City::default());
	gs.cities[city].owner = 1;
	let deferred = &mut gs.deferred_deletions;
	gs.city_list.put(deferred, 0, city);
	gs.tiles[tile].city_index = 0;
	assert!(gs.tiles[tile].has_road(gs, 0));
	gs.tiles[tile].continent = 5;
	gs.players[1].target_city_by_landmass = Some(vec![0; 2]);
	assert!(!gs.tiles[tile].is_offensive_target(gs, 1));
	assert!(!gs.tiles[tile].is_offensive_target(gs, 40));
	gs.tiles[tile].continent = 1;
	assert!(gs.tiles[tile].is_offensive_target(gs, 1));

	// The network queue: a message shorter than its head is held with zeros
	// past its bytes, a save of a message whose head's size is more than its
	// bytes writes zeros past them, and a read stops at a message past the
	// save's end or shorter than its head, its node linked without one.
	gs.mp_peer.queue = NetQueue::new();
	gs.mp_peer.queue.add(vec![0x10, 0, 0, 0, 0x2e, 0, 0, 0]);
	let mut long = message(9, 1, 0x2e, 2);
	long[0] = 0x40;
	gs.mp_peer.queue.add(long);
	let mut saved = [0xffu8; 0x100];
	let n = NetQueue::write_data(gs, &mut saved);
	// The short one first (its step 0), its head's 0x10 bytes of which it
	// holds 8; then the long one's 0x40, of which it holds 0x30.
	assert_eq!(n, 4 + 0x10 + 0x40);
	assert_eq!(&saved[..4], &2u32.to_le_bytes());
	assert!(saved[4 + 8..4 + 0x10].iter().all(|&b| b == 0));
	assert!(
		saved[4 + 0x10 + 0x30..4 + 0x10 + 0x40]
			.iter()
			.all(|&b| b == 0)
	);
	let mut cut = vec![2, 0, 0, 0];
	cut.extend(message(5, 1, 0x0e, 1));
	cut.extend(&message(6, 1, 0x0e, 1)[..0x20]);
	let mut q = NetQueue::new();
	assert_eq!(q.read_data(&cut), 4 + 0x30);
	let first = q.head.unwrap();
	let second = q.nodes[first].next.unwrap();
	assert!(q.nodes[second].message.is_none());
	let mut short = vec![1, 0, 0, 0];
	short.extend([0x10, 0, 0, 0, 0x2e, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]);
	let mut q = NetQueue::new();
	assert_eq!(q.read_data(&short), 4);
	assert!(q.nodes[q.head.unwrap()].message.is_none());
	// A message tied with the first by its step, time and kind, both of
	// senders of 11 or more: first.
	let mut q = NetQueue::new();
	q.add(message(5, 1, 0x0e, 0x20));
	assert_eq!(
		q.add(message(5, 1, 0x0e, 0x30)),
		crate::net::net_queue::Added::Sender(0x30)
	);
	let first = q.head.unwrap();
	assert_eq!(q.nodes[first].message.as_ref().unwrap()[0x10], 0x30);
}
