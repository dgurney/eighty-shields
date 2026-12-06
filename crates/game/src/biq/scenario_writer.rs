//! The scenario file written. The writer opens the file with fopen's "wb"
//! and writes "BICQ", VER# and the sections that its request mask has, in a
//! fixed order: BLDG to WSIZ (the rules, FLAV among them), the map's WCHR,
//! WMAP, TILE and CONT, then SLOC, CITY, UNIT and CLNY, then GAME and LEAD.
//! A section is its tag and its count, `fwrite(&x, 4, 1, file)` each, then
//! each record by the record's write (writer.rs), with the count and the
//! array read again before each record. The writer writes the sections of
//! BLDG to PRTO, FLAV and RULE itself, as the original inlines them, and has
//! the section writers write the others; then it flushes the file, takes its
//! length for biq_size and closes it.
//!
//! A section's array that holds fewer records than its count (none where
//! its allocation failed) has only those written, where the original's
//! writes read past it. The original's debug output (the version saved, a
//! file it cannot open) is to the empty logger (0x005f9920), which is not
//! called.

use civ3_base::crt::CrtFile;
use civ3_base::crt::streams::{fclose, fflush, fopen, ftell, fwrite};
use civ3_base::fourcc;
use civ3_base::literals::source::str_wb;

use crate::biq::building::Building;
use crate::biq::citizen::Citizen;
use crate::biq::civilization::Civilization;
use crate::biq::culture::Culture;
use crate::biq::difficulty::Difficulty;
use crate::biq::era::Era;
use crate::biq::espionage::Espionage;
use crate::biq::experience::Experience;
use crate::biq::game_rules::{GameSetup, Rules};
use crate::biq::government::Government;
use crate::biq::leader::Leader;
use crate::biq::map_objects::{City, Colony, StartLocation, Unit};
use crate::biq::records::record_at;
use crate::biq::resource::Resource;
use crate::biq::tech::Tech;
use crate::biq::terrain::Terrain;
use crate::biq::unit_type::UnitType;
use crate::biq::worker_job::WorkerJob;
use crate::biq::world_size::WorldSize;
use crate::biq::writer::RecordWriter;
use crate::map::Map;
use crate::scenario::{BiqVersion, Scenario};
use crate::state::GameState;

/// The tags that no record's type has.
const version_tag: u32 = fourcc(b"VER#");
const flavors_tag: u32 = fourcc(b"FLAV");
const continents_tag: u32 = fourcc(b"CONT");
const tiles_tag: u32 = fourcc(b"TILE");
const world_characteristics_tag: u32 = fourcc(b"WCHR");
const world_map_tag: u32 = fourcc(b"WMAP");

fn put(file: &mut CrtFile, value: u32) {
	fwrite(&value.to_le_bytes(), 4, 1, file);
}

/// Each record of a section's array, by its write, as many as the count
/// (read again before each record, as the section writers do).
fn records<V>(
	file: &mut CrtFile,
	count: i32,
	array: &mut Option<Vec<V>>,
	mut write: impl FnMut(&mut V, &mut CrtFile) -> i32,
) {
	for i in 0..count {
		if let Some(record) = record_at(array, i as u32 as usize) {
			write(record, file);
		}
	}
}

/// A section: its tag, its count and its records.
fn section<V>(
	file: &mut CrtFile,
	tag: u32,
	count: i32,
	array: &mut Option<Vec<V>>,
	write: impl FnMut(&mut V, &mut CrtFile) -> i32,
) {
	put(file, tag);
	put(file, count as u32);
	records(file, count, array, write);
}

// ------------------------------------------------------------ VER#

impl BiqVersion {
	/// VER#'s record to `file`: its length, its fields after it, and then the
	/// length again, at its place, as the sum of what fwrite wrote of them
	/// (writer.rs). Returns fseek's result.
	pub fn write(&mut self, file: &mut CrtFile) -> i32 {
		let mut w = RecordWriter::new(file);
		w.one_field(&self.unknown_4);
		w.one_field(&self.unknown_8);
		w.one_field(&self.major);
		w.one_field(&self.minor);
		w.one_field(&self.description);
		w.one_field(&self.title);
		w.finish()
	}
}

// ------------------------------------------------------------ the section writers

impl Scenario {
	pub fn write_cities(&mut self, file: &mut CrtFile) {
		section(
			file,
			City::tag,
			self.city_count,
			&mut self.cities,
			City::write,
		);
	}

	pub fn write_colonies(&mut self, file: &mut CrtFile) {
		section(
			file,
			Colony::tag,
			self.colony_count,
			&mut self.colonies,
			Colony::write,
		);
	}

	pub fn write_leaders(&mut self, file: &mut CrtFile) {
		section(
			file,
			Leader::tag,
			self.leader_count,
			&mut self.leaders,
			Leader::write,
		);
	}

	pub fn write_civilizations(&mut self, file: &mut CrtFile) {
		section(
			file,
			Civilization::tag,
			self.civilization_count,
			&mut self.civilizations,
			Civilization::write,
		);
	}

	pub fn write_start_locations(&mut self, file: &mut CrtFile) {
		section(
			file,
			StartLocation::tag,
			self.start_location_count,
			&mut self.start_locations,
			StartLocation::write,
		);
	}

	pub fn write_techs(&mut self, file: &mut CrtFile) {
		section(
			file,
			Tech::tag,
			self.tech_count,
			&mut self.techs,
			Tech::write,
		);
	}

	pub fn write_terrains(&mut self, file: &mut CrtFile) {
		section(
			file,
			Terrain::tag,
			self.terrain_count,
			&mut self.terrains,
			Terrain::write,
		);
	}

	pub fn write_worker_jobs(&mut self, file: &mut CrtFile) {
		section(
			file,
			WorkerJob::tag,
			self.worker_job_count,
			&mut self.worker_jobs,
			WorkerJob::write,
		);
	}

	pub fn write_units(&mut self, file: &mut CrtFile) {
		section(
			file,
			Unit::tag,
			self.unit_count,
			&mut self.units,
			Unit::write,
		);
	}

	pub fn write_world_sizes(&mut self, file: &mut CrtFile) {
		section(
			file,
			WorldSize::tag,
			self.world_size_count,
			&mut self.world_sizes,
			WorldSize::write,
		);
	}

	pub fn write_game_setup(&mut self, file: &mut CrtFile) {
		put(file, GameSetup::tag);
		put(file, 1);
		self.game_setup.write(file);
	}

	pub fn write_world_characteristics(gs: &mut GameState, file: &mut CrtFile) {
		put(file, world_characteristics_tag);
		put(file, 1);
		gs.scenario.map.world.write_biq(file);
	}

	pub fn write_world_map(gs: &mut GameState, file: &mut CrtFile) {
		put(file, world_map_tag);
		put(file, 1);
		Map::write_biq(gs, file);
	}

	/// The tiles by their index, as the map gives them (map::tile), as many
	/// as its tile_count, unsigned.
	pub fn write_tiles(gs: &mut GameState, file: &mut CrtFile) {
		put(file, tiles_tag);
		put(file, u32::from(gs.scenario.map.tile_count));
		for i in 0..i32::from(gs.scenario.map.tile_count) {
			let tile = gs.scenario.map.tile(gs, i);
			gs.tiles[tile].write_biq(file);
		}
	}

	pub fn write_continents(gs: &mut GameState, file: &mut CrtFile) {
		put(file, continents_tag);
		put(file, gs.scenario.map.continent_count() as u32);
		for i in 0..gs.scenario.map.continent_count() {
			let continent = gs
				.scenario
				.map
				.continents
				.as_ref()
				.and_then(|continents| continents.get(i as u32 as usize).copied());
			if let Some(continent) = continent {
				gs.continents[continent].write_biq(file);
			}
		}
	}

	/// The writer (path, mask): the file at `path` written anew, "BICQ", VER#
	/// with the version 12.8, then the sections that the mask has, in the
	/// original's order; biq_size the file's length. The mask's LEAD bit is
	/// cleared where the scenario has no LEAD records or no human player. 0, or
	/// 6 where the file cannot be opened. Only the mask's first three words are
	/// read.
	pub fn write_file(gs: &mut GameState, path: &[u8], mask: &mut [u32; 5]) -> i32 {
		const cannot_open: i32 = 6;
		let s = &mut *gs.scenario;
		// Without LEAD records or a human player, no LEAD section.
		if s.leader_count <= 0 || s.first_human_player < 0 {
			mask[2] &= !2u32;
		}
		let wanted = |word: usize, bits: u32| mask[word] & bits != 0;
		let Some(mut file) = fopen(path, str_wb.get()) else {
			return cannot_open;
		};
		let f = &mut file;
		put(f, Scenario::magic_bicq);
		put(f, version_tag);
		put(f, 1);
		s.version.major = 12;
		s.version.minor = 8;
		s.version.write(f);
		// The sections the writer writes itself: the tag, the count and each
		// record.
		if wanted(0, 1) {
			section(
				f,
				Building::tag,
				s.building_count,
				&mut s.buildings,
				Building::write,
			);
		}
		if wanted(0, 2) {
			section(
				f,
				Citizen::tag,
				s.citizen_count,
				&mut s.citizens,
				Citizen::write,
			);
		}
		if wanted(0, 4) {
			section(
				f,
				Culture::tag,
				s.culture_count,
				&mut s.cultures,
				Culture::write,
			);
		}
		if wanted(0, 8) {
			section(
				f,
				Difficulty::tag,
				s.difficulty_count,
				&mut s.difficulties,
				Difficulty::write,
			);
		}
		if wanted(0, 0x10) {
			section(f, Era::tag, s.era_count, &mut s.eras, Era::write);
		}
		if wanted(0, 0x20) {
			section(
				f,
				Espionage::tag,
				s.espionage_count,
				&mut s.espionage,
				Espionage::write,
			);
		}
		if wanted(0, 0x40) {
			section(
				f,
				Experience::tag,
				s.experience_count,
				&mut s.experience,
				Experience::write,
			);
		}
		if wanted(0, 0x10000) {
			// FLAV's object writes its count and records itself.
			put(f, flavors_tag);
			if let Some(flavors) = s.flavors.as_mut() {
				flavors.write(f);
			}
		}
		if wanted(0, 0x80) {
			section(
				f,
				Resource::tag,
				s.resource_count,
				&mut s.resources,
				Resource::write,
			);
		}
		if wanted(0, 0x100) {
			section(
				f,
				Government::tag,
				s.government_count,
				&mut s.governments,
				Government::write,
			);
		}
		if wanted(0, 0x200) {
			put(f, Rules::tag);
			put(f, 1);
			s.rules.write(f);
		}
		if wanted(0, 0x400) {
			section(
				f,
				UnitType::tag,
				s.unit_type_count,
				&mut s.unit_types,
				UnitType::write,
			);
		}
		// The others by their writers, in this order.
		if wanted(0, 0x800) {
			s.write_civilizations(f);
		}
		if wanted(0, 0x1000) {
			s.write_techs(f);
		}
		if wanted(0, 0x4000) {
			s.write_worker_jobs(f);
		}
		if wanted(0, 0x2000) {
			s.write_terrains(f);
		}
		if wanted(0, 0x8000) {
			s.write_world_sizes(f);
		}
		if wanted(1, 0x80) {
			Scenario::write_world_characteristics(gs, f);
		}
		if wanted(1, 0x10) {
			Scenario::write_world_map(gs, f);
		}
		if wanted(1, 0x40) {
			Scenario::write_tiles(gs, f);
		}
		if wanted(1, 0x20) {
			Scenario::write_continents(gs, f);
		}
		let s = &mut *gs.scenario;
		if wanted(1, 4) {
			s.write_start_locations(f);
		}
		if wanted(1, 1) {
			s.write_cities(f);
		}
		if wanted(1, 8) {
			s.write_units(f);
		}
		if wanted(1, 2) {
			s.write_colonies(f);
		}
		if wanted(2, 1) {
			s.write_game_setup(f);
		}
		if wanted(2, 2) {
			s.write_leaders(f);
		}
		fflush(Some(f));
		s.biq_size = ftell(f) as u32;
		fclose(file);
		0
	}
}
