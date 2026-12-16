//! The scenario file written. The writer opens the file with fopen's "wb"
//! and writes "BICQ", VER# and the sections that its request mask has, in a
//! fixed order: BLDG to WSIZ (the rules, FLAV among them), the map's WCHR,
//! WMAP, TILE and CONT, then SLOC, CITY, UNIT and CLNY, then GAME and LEAD.
//! A section is its tag and its count, `fwrite(&x, 4, 1, file)` each, then
//! each record by the record's write (writer.rs). The writer writes the
//! sections of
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
use civ3_base::literals::source::STR_WB;

use crate::biq::building::Building;
use crate::biq::citizen::CitizenType;
use crate::biq::civilization::GameRace;
use crate::biq::culture::CulturalOpinion;
use crate::biq::difficulty::DifficultyLevel;
use crate::biq::era::Era;
use crate::biq::espionage::EspionageMission;
use crate::biq::expanded;
use crate::biq::experience::ExperienceLevel;
use crate::biq::game_rules::{Rules, ScenarioGameInfo};
use crate::biq::government::GovernmentType;
use crate::biq::leader::LeaderInfo;
use crate::biq::map_objects::{CityInfo, ColonyInfo, StartLocationInfo, UnitInfo};
use crate::biq::resource::Resource;
use crate::biq::tech::Tech;
use crate::biq::terrain::TerrainInfo;
use crate::biq::unit_type::UnitPrototype;
use crate::biq::worker_job::TerraformImprovement;
use crate::biq::world_size::WorldSize;
use crate::biq::writer::RecordWriter;
use crate::map::Civ3World;
use crate::scenario::{BiqVersion, Scenario};
use crate::state::GameState;

/// The tags that no record's type has.
const VERSION_TAG: u32 = fourcc(b"VER#");
const FLAVORS_TAG: u32 = fourcc(b"FLAV");
const CONTINENTS_TAG: u32 = fourcc(b"CONT");
const TILES_TAG: u32 = fourcc(b"TILE");
const WORLD_CHARACTERISTICS_TAG: u32 = fourcc(b"WCHR");
const WORLD_MAP_TAG: u32 = fourcc(b"WMAP");

fn put(file: &mut CrtFile, value: u32) {
	fwrite(&value.to_le_bytes(), 4, 1, file);
}

/// The records of a section's array that its count has, as far as the
/// array has them.
fn counted<V>(array: Option<&[V]>, count: i32) -> impl Iterator<Item = &V> {
	array.unwrap_or_default().iter().take(count.max(0) as usize)
}

/// A section: its tag, its count and its records, each by its write.
fn section<V>(
	file: &mut CrtFile,
	tag: u32,
	count: i32,
	array: Option<&[V]>,
	write: impl Fn(&V, &mut CrtFile),
) {
	put(file, tag);
	put(file, count as u32);
	for record in counted(array, count) {
		write(record, file);
	}
}

// ------------------------------------------------------------ VER#

impl BiqVersion {
	/// VER#'s record to `file`: its length, its fields after it, and then the
	/// length again, at its place, as the sum of what fwrite wrote of them
	/// (writer.rs).
	pub fn write(&self, file: &mut CrtFile) {
		let mut w = RecordWriter::new(file);
		w.one_field(&self.unused_word);
		w.one_field(&self.reserved);
		w.one_field(&self.major);
		w.one_field(&self.minor);
		w.one_field(&self.description);
		w.one_field(&self.title);
		w.finish();
	}
}

// ------------------------------------------------------------ the section writers

impl Scenario {
	pub fn write_cities(&self, file: &mut CrtFile) {
		section(
			file,
			CityInfo::TAG,
			self.city_count,
			self.cities.as_deref(),
			CityInfo::write,
		);
	}

	pub fn write_colonies(&self, file: &mut CrtFile) {
		section(
			file,
			ColonyInfo::TAG,
			self.colony_count,
			self.colonies.as_deref(),
			ColonyInfo::write,
		);
	}

	pub fn write_leaders(&self, file: &mut CrtFile) {
		section(
			file,
			LeaderInfo::TAG,
			self.leader_count,
			self.leaders.as_deref(),
			LeaderInfo::write,
		);
	}

	pub fn write_civilizations(&self, file: &mut CrtFile) {
		section(
			file,
			GameRace::TAG,
			self.civilization_count,
			self.civilizations.as_deref(),
			GameRace::write,
		);
	}

	pub fn write_start_locations(&self, file: &mut CrtFile) {
		section(
			file,
			StartLocationInfo::TAG,
			self.start_location_count,
			self.start_locations.as_deref(),
			StartLocationInfo::write,
		);
	}

	pub fn write_techs(&self, file: &mut CrtFile) {
		section(
			file,
			Tech::TAG,
			self.tech_count,
			self.techs.as_deref(),
			Tech::write,
		);
	}

	/// TERR's records, which their write changes.
	pub fn write_terrains(&mut self, file: &mut CrtFile) {
		put(file, TerrainInfo::TAG);
		put(file, self.terrain_count as u32);
		let count = self.terrain_count.max(0) as usize;
		for terrain in self.terrains.iter_mut().flatten().take(count) {
			terrain.write(file);
		}
	}

	pub fn write_worker_jobs(&self, file: &mut CrtFile) {
		section(
			file,
			TerraformImprovement::TAG,
			self.worker_job_count,
			self.worker_jobs.as_deref(),
			TerraformImprovement::write,
		);
	}

	pub fn write_units(&self, file: &mut CrtFile) {
		section(
			file,
			UnitInfo::TAG,
			self.unit_count,
			self.units.as_deref(),
			UnitInfo::write,
		);
	}

	pub fn write_world_sizes(&self, file: &mut CrtFile) {
		section(
			file,
			WorldSize::TAG,
			self.world_size_count,
			self.world_sizes.as_deref(),
			WorldSize::write,
		);
	}

	pub fn write_game_setup(&self, file: &mut CrtFile) {
		put(file, ScenarioGameInfo::TAG);
		put(file, 1);
		self.game_setup.write(file);
	}

	pub fn write_world_characteristics(gs: &GameState, file: &mut CrtFile) {
		put(file, WORLD_CHARACTERISTICS_TAG);
		put(file, 1);
		gs.scenario.map.world.write_biq(file);
	}

	pub fn write_world_map(gs: &GameState, file: &mut CrtFile) {
		put(file, WORLD_MAP_TAG);
		put(file, 1);
		Civ3World::write_biq(gs, file);
	}

	/// The tiles by their index, as the map gives them (map::tile), as many
	/// as its tile_count, unsigned.
	pub fn write_tiles(gs: &mut GameState, file: &mut CrtFile) {
		put(file, TILES_TAG);
		put(file, u32::from(gs.scenario.map.tile_count));
		for i in 0..i32::from(gs.scenario.map.tile_count) {
			let tile = gs.scenario.map.tile(gs, i);
			gs.tiles[tile].write_biq(file);
		}
	}

	pub fn write_continents(gs: &GameState, file: &mut CrtFile) {
		let map = &gs.scenario.map;
		put(file, CONTINENTS_TAG);
		put(file, map.continent_count() as u32);
		for &continent in counted(map.continents.as_deref(), map.continent_count()) {
			gs.continents[continent].write_biq(file);
		}
	}

	/// The writer (path, mask): the file at `path` written anew, "BICQ", VER#
	/// with the rules' format version, then the sections that the mask has, in the
	/// original's order; biq_size the file's length. The mask's LEAD bit is
	/// cleared where the scenario has no LEAD records or no human player.
	/// Whether the file could be opened. Only the mask's first three words
	/// are read.
	pub fn write_file(gs: &mut GameState, path: &[u8], mut mask: [u32; 5]) -> bool {
		let s = &mut *gs.scenario;
		// Without LEAD records or a human player, no LEAD section.
		if s.leader_count <= 0 || s.first_human_player < 0 {
			mask[2] &= !2u32;
		}
		let wanted = |word: usize, bits: u32| mask[word] & bits != 0;
		let Some(mut file) = fopen(path, STR_WB) else {
			return false;
		};
		let f = &mut file;
		put(f, Scenario::MAGIC_BICQ);
		put(f, VERSION_TAG);
		put(f, 1);
		(s.version.major, s.version.minor) = if wanted(0, 0x800) && gs.expanded_civs.is_some() {
			expanded::BIQ_VERSION
		} else if wanted(0, 0x8000) && s.size_choices() > WorldSize::LEGACY_COUNT {
			WorldSize::BIQ_VERSION
		} else {
			(12, 8)
		};
		s.version.write(f);
		// The sections the writer writes itself: the tag, the count and each
		// record.
		if wanted(0, 1) {
			section(
				f,
				Building::TAG,
				s.building_count,
				s.buildings.as_deref(),
				Building::write,
			);
		}
		if wanted(0, 2) {
			section(
				f,
				CitizenType::TAG,
				s.citizen_count,
				s.citizens.as_deref(),
				CitizenType::write,
			);
		}
		if wanted(0, 4) {
			section(
				f,
				CulturalOpinion::TAG,
				s.culture_count,
				s.cultures.as_deref(),
				CulturalOpinion::write,
			);
		}
		if wanted(0, 8) {
			section(
				f,
				DifficultyLevel::TAG,
				s.difficulty_count,
				s.difficulties.as_deref(),
				DifficultyLevel::write,
			);
		}
		if wanted(0, 0x10) {
			section(f, Era::TAG, s.era_count, s.eras.as_deref(), Era::write);
		}
		if wanted(0, 0x20) {
			section(
				f,
				EspionageMission::TAG,
				s.espionage_count,
				s.espionage.as_deref(),
				EspionageMission::write,
			);
		}
		if wanted(0, 0x40) {
			section(
				f,
				ExperienceLevel::TAG,
				s.experience_count,
				s.experience.as_deref(),
				ExperienceLevel::write,
			);
		}
		if wanted(0, 0x10000) {
			// FLAV's object writes its count and records itself.
			put(f, FLAVORS_TAG);
			if let Some(flavors) = s.flavors.as_mut() {
				flavors.write(f);
			}
		}
		if wanted(0, 0x80) {
			section(
				f,
				Resource::TAG,
				s.resource_count,
				s.resources.as_deref(),
				Resource::write,
			);
		}
		if wanted(0, 0x100) {
			section(
				f,
				GovernmentType::TAG,
				s.government_count,
				s.governments.as_deref(),
				GovernmentType::write,
			);
		}
		if wanted(0, 0x200) {
			put(f, Rules::TAG);
			put(f, 1);
			s.rules.write(f);
		}
		if wanted(0, 0x400) {
			section(
				f,
				UnitPrototype::TAG,
				s.unit_type_count,
				s.unit_types.as_deref(),
				UnitPrototype::write,
			);
		}
		// The others by their writers, in this order.
		if wanted(0, 0x800) {
			if let Some(extra) = &gs.expanded_civs {
				put(f, expanded::TAG);
				put(f, 1);
				extra.write(f);
			}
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
		fflush(f);
		s.biq_size = ftell(f) as u32;
		fclose(file);
		true
	}
}
