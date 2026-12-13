//! The scenario: the rules and setup that a.biq file holds (or the game's
//! conquests.biq), as the loader keeps them. The game has one, at a fixed
//! place of the game's state; a saved game embeds its BIQ data. The map is
//! part of it.

use civ3_base::hash::Hasher;
use civ3_base::layout::SavedRange;
use civ3_base::{Arena, Fields, FixedString, fourcc, saved};

use crate::battle_manager::BattleManager;
use crate::biq::building::Building;
use crate::biq::citizen::CitizenType;
use crate::biq::civilization::GameRace;
use crate::biq::culture::CulturalOpinion;
use crate::biq::difficulty::DifficultyLevel;
use crate::biq::era::Era;
use crate::biq::espionage::EspionageMission;
use crate::biq::experience::ExperienceLevel;
use crate::biq::flavor::GameFlavor;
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
use crate::engine::dataio::DataIOBase;
use crate::map::{Civ3World, Tile};

/// The VER# record, the first of a BIQ file, which the loader reads into
/// the scenario as it is in the file from its length on.
#[derive(Fields, Clone, Default, PartialEq)]
pub struct BiqVersion {
	/// 0x000, of the record's length, the bytes not read
	pub unread: u32,
	/// 0x004, untouched by reset. Some editors write the debug heap pattern here.
	pub unused_word: u32,
	/// 0x008, zero on reset and absent from the eight-byte VER# record.
	pub reserved: u32,
	/// 0x00c, 2 to 12
	pub major: u32,
	/// 0x010
	pub minor: u32,
	/// 0x014
	pub description: FixedString<640>,
	/// 0x294
	pub title: FixedString<64>,
}

/// The start of a BIQ file (after DCL decompression), where it is in the
/// game's memory: a saved game's copy, or the scenario writer's file mapped.
/// The loader reads it field by field with fread.
#[derive(Fields, Clone, Default, PartialEq)]
pub struct BiqHeader {
	/// 0x00, Scenario::magic_bic, magic_bicx or magic_bicq
	pub magic: u32,
	/// 0x04, "VER#"
	pub section: u32,
	/// 0x08, 1
	pub count: i32,
	/// 0x0c, the record as the scenario keeps it, from its length (0x2d0,
	/// which `unread` holds) on.
	pub version: BiqVersion,
}

/// The scenario object, the BIQ data (ScenarioBase, 0x0000 to 0x3e2f,
/// whose base class has vtable 0x0066a654) and the game's own fields after
/// it, then the battle and the map (Scenario, vtable 0x0066a63c). The
/// section counts are signed, and each array is the count's records, or
/// none. The records have their fields as in the file (`crate::biq`), and
/// so do the GAME and RULE objects. Most readers keep what is left of a
/// record's length at its start as they read the fields (a field only while
/// enough is left), GOVT's, TERR's and RACE's further in, and those of the
/// map's sections and GAME's in their file's argument slot.
#[derive(Fields, Clone, Default)]
pub struct Scenario {
	/// 0x0000, the DataIO base, "BIC ": the saved game's record of 0x124 to 0x32f
	pub io: DataIOBase,
	/// 0x001c, the default rules it has: 1 conquests.biq's, 2 civ3F.bix's, 0 others
	pub rules_kind: u8,
	/// 0x001d, the rules_kind of the default rules the load sequence loaded last
	pub default_rules_kind: u8,
	/// 0x001e, the last load sequence's load succeeded
	pub loaded: u8,
	/// 0x001f, the default rules' file instead of rules_kind's, or empty
	pub rules_file: FixedString<0x104>,
	/// 0x0124, the BIQ data's bytes
	#[save(at = 0x124)]
	pub biq_size: u32,
	/// 0x0128, the scenario's folder: its file without the extension
	#[save(at = 0x128)]
	pub path: FixedString<0x104>,
	/// 0x022c, the scenario's file, which set_scenario_folder sets the folder from
	#[save(at = 0x22c)]
	pub file: FixedString<0x104>,
	/// 0x0330, set_scenario_folder (or a saved game's record) changed the folder
	pub path_changed: u8,
	/// 0x0331, set while a saved game's scenario loads, cleared after default rules
	pub loaded_from_stream: u8,
	/// 0x0332, set while the "BIC " record's read loads a saved game's scenario
	pub from_saved_game: u8,
	/// 0x0333, Civilization III's, with a '\' at its end: empty until it is asked for
	pub civ3_folder: FixedString<0x104>,
	/// 0x0437, Play the World's, the same
	pub ptw_folder: FixedString<0x104>,
	/// 0x063f, the file the loader reads
	#[layout(offset = 0x63f)]
	pub load_path: FixedString<0x104>,
	/// 0x0743, the resolver's result: where it found a file, or the file's name
	pub found: FixedString<0x104>,
	/// 0x0848, by the bits of the loader's request mask
	pub sections_loaded: [u32; 5],
	/// 0x085c, the last CTZN record whose first field is set
	pub default_citizen: i32,
	/// 0x0860, the lowest CULT ratio_percent, 0 before the CULT records are read
	pub lowest_culture_ratio: i32,
	/// 0x0864, its record's index, -1 before
	pub lowest_culture_ratio_index: i32,
	/// 0x0868, the last GOVT record that is_default, else 0
	pub default_government: i32,
	/// 0x086c, the first LEAD record that is human, or -1 without records
	pub first_human_player: i32,
	/// 0x0870, the TECH records whose era is not -1
	pub dated_tech_count: i32,
	/// 0x0874, the PRTO records that are no other's strategy
	pub base_unit_type_count: i32,
	/// 0x0878, BLDG
	pub building_count: i32,
	/// 0x087c, CITY
	pub city_count: i32,
	/// 0x0880, CTZN
	pub citizen_count: i32,
	/// 0x0884, CLNY
	pub colony_count: i32,
	/// 0x0888, CULT
	pub culture_count: i32,
	/// 0x088c, DIFF
	pub difficulty_count: i32,
	/// 0x0890, ERAS: always 4
	pub era_count: i32,
	/// 0x0894, ESPN
	pub espionage_count: i32,
	/// 0x0898, EXPR: always 4
	pub experience_count: i32,
	/// 0x089c, GOOD
	pub resource_count: i32,
	/// 0x08a0, GOVT
	pub government_count: i32,
	/// 0x08a4, LEAD
	pub leader_count: i32,
	/// 0x08a8, PRTO
	pub unit_type_count: i32,
	/// 0x08ac, RACE, including barbarians
	pub civilization_count: i32,
	/// 0x08b0, SLOC
	pub start_location_count: i32,
	/// 0x08b4, TECH
	pub tech_count: i32,
	/// 0x08b8, TFRM
	pub worker_job_count: i32,
	/// 0x08bc, TERR: always 14
	pub terrain_count: i32,
	/// 0x08c0, UNIT
	pub unit_count: i32,
	/// 0x08c4, WSIZ
	pub world_size_count: i32,
	/// 0x08c8, the last GOVT record that is_transition, else -1
	pub transition_government: i32,
	/// 0x08cc, VER#
	pub version: BiqVersion,
	/// 0x0ba0, a version before 12.03, or 12 terrains
	pub old_format: u8,
	/// 0x0ba4
	#[hash(custom)]
	pub buildings: Option<Vec<Building>>,
	/// 0x0ba8
	#[hash(custom)]
	pub citizens: Option<Vec<CitizenType>>,
	/// 0x0bac
	#[hash(custom)]
	pub cities: Option<Vec<CityInfo>>,
	/// 0x0bb0
	#[hash(custom)]
	pub colonies: Option<Vec<ColonyInfo>>,
	/// 0x0bb4
	#[hash(custom)]
	pub cultures: Option<Vec<CulturalOpinion>>,
	/// 0x0bb8
	#[hash(custom)]
	pub difficulties: Option<Vec<DifficultyLevel>>,
	/// 0x0bbc
	#[hash(custom)]
	pub eras: Option<Vec<Era>>,
	/// 0x0bc0
	#[hash(custom)]
	pub espionage: Option<Vec<EspionageMission>>,
	/// 0x0bc4
	#[hash(custom)]
	pub experience: Option<Vec<ExperienceLevel>>,
	/// 0x0bc8, GAME
	pub game_setup: ScenarioGameInfo,
	/// 0x3cc8
	#[hash(custom)]
	pub civilizations: Option<Vec<GameRace>>,
	/// 0x3ccc
	#[hash(custom)]
	pub resources: Option<Vec<Resource>>,
	/// 0x3cd0
	#[hash(custom)]
	pub governments: Option<Vec<GovernmentType>>,
	/// 0x3cd4
	#[hash(custom)]
	pub leaders: Option<Vec<LeaderInfo>>,
	/// 0x3cd8
	#[hash(custom)]
	pub unit_types: Option<Vec<UnitPrototype>>,
	/// 0x3cdc, RULE
	pub rules: Rules,
	/// 0x3e14
	#[hash(custom)]
	pub start_locations: Option<Vec<StartLocationInfo>>,
	/// 0x3e18
	#[hash(custom)]
	pub techs: Option<Vec<Tech>>,
	/// 0x3e1c
	#[hash(custom)]
	pub worker_jobs: Option<Vec<TerraformImprovement>>,
	/// 0x3e20
	#[hash(custom)]
	pub terrains: Option<Vec<TerrainInfo>>,
	/// 0x3e24
	#[hash(custom)]
	pub units: Option<Vec<UnitInfo>>,
	/// 0x3e28
	#[hash(custom)]
	pub world_sizes: Option<Vec<WorldSize>>,
	/// 0x3e2c, the FLAV section's object
	#[hash(presence)]
	pub flavors: Option<Box<GameFlavor>>,
	// The game's own, after the BIQ data (0x0000 to 0x3e2f, whose base
	// class has vtable 0x0066a654; the whole object's is 0x0066a63c).
	/// 0x3e30, the run's arguments (scenario::run)
	pub screen_width: i32,
	/// 0x3e34
	pub screen_height: i32,
	/// 0x3e38, from the preferences' MapZoom
	pub map_zoomed: u8,
	/// 0x3e3c, Art\ExplosionPalette.pcx's palette, which the interface's art loads
	#[hash(presence)]
	pub explosion_palette: Option<Vec<u16>>,
	/// 0x3e40, the battle
	pub battle_manager: BattleManager,
	/// 0x3e64
	#[hash(custom)]
	pub map: Civ3World,
}

/// The "BIC " record's block: from biq_size to the file's last byte.
pub const SCENARIO_BLOCK: SavedRange = saved!(Scenario, "biq_size", "file");

/// The game's scenario as a record (its "BIC " record's DataIO): the one
/// scenario, at its place in the game's state.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct TheScenario;

impl Scenario {
	/// The magics a BIQ file can start with: the loader takes all three,
	/// and the writer writes BICQ.
	pub const MAGIC_BIC: u32 = fourcc(b"BIC ");
	pub const MAGIC_BICX: u32 = fourcc(b"BICX");
	pub const MAGIC_BICQ: u32 = fourcc(b"BICQ");

	/// The walk of the scenario: its fields, with only the
	/// presence of the FLAV object, which init_flavors owns, and of the
	/// palette, which is the interface's art; the map with its tiles; then
	/// each section's records, as many as its count.
	pub fn visit_in(&self, h: &mut Hasher<'_>, tiles: &Arena<Tile>) {
		h.fields(self);
		h.group("map", |h| self.map.visit_in(h, tiles));
		h.array(
			"buildings",
			self.buildings.as_deref(),
			i64::from(self.building_count),
		);
		h.array(
			"citizens",
			self.citizens.as_deref(),
			i64::from(self.citizen_count),
		);
		h.array("cities", self.cities.as_deref(), i64::from(self.city_count));
		h.array(
			"colonies",
			self.colonies.as_deref(),
			i64::from(self.colony_count),
		);
		h.array(
			"cultures",
			self.cultures.as_deref(),
			i64::from(self.culture_count),
		);
		h.array(
			"difficulties",
			self.difficulties.as_deref(),
			i64::from(self.difficulty_count),
		);
		h.array("eras", self.eras.as_deref(), i64::from(self.era_count));
		h.array(
			"espionage",
			self.espionage.as_deref(),
			i64::from(self.espionage_count),
		);
		h.array(
			"experience",
			self.experience.as_deref(),
			i64::from(self.experience_count),
		);
		h.array(
			"civilizations",
			self.civilizations.as_deref(),
			i64::from(self.civilization_count),
		);
		h.array(
			"resources",
			self.resources.as_deref(),
			i64::from(self.resource_count),
		);
		h.array(
			"governments",
			self.governments.as_deref(),
			i64::from(self.government_count),
		);
		h.array(
			"leaders",
			self.leaders.as_deref(),
			i64::from(self.leader_count),
		);
		h.array(
			"unit_types",
			self.unit_types.as_deref(),
			i64::from(self.unit_type_count),
		);
		h.array(
			"start_locations",
			self.start_locations.as_deref(),
			i64::from(self.start_location_count),
		);
		h.array("techs", self.techs.as_deref(), i64::from(self.tech_count));
		h.array(
			"worker_jobs",
			self.worker_jobs.as_deref(),
			i64::from(self.worker_job_count),
		);
		h.array(
			"terrains",
			self.terrains.as_deref(),
			i64::from(self.terrain_count),
		);
		h.array("units", self.units.as_deref(), i64::from(self.unit_count));
		h.array(
			"world_sizes",
			self.world_sizes.as_deref(),
			i64::from(self.world_size_count),
		);
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_saves::<Scenario>(&[
			("biq_size", 0x124, 4),
			("path", 0x128, 0x104),
			("file", 0x22c, 0x104),
		]);
		assert_eq!(
			(
				SCENARIO_BLOCK.first,
				SCENARIO_BLOCK.last,
				SCENARIO_BLOCK.file_first,
				SCENARIO_BLOCK.size()
			),
			(0x124, 0x22c, 0x124, 0x20c)
		);
	}
}
