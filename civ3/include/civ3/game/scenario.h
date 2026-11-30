// The scenario: the rules and setup that a .biq file holds (or the game's
// conquests.biq), as the loader keeps them. The game has one,
// a static object; a saved game embeds its BIQ data. The map is part of it.
#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/guest/word.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/citizen.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/culture.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/biq/era.h"
#include "civ3/game/biq/espionage.h"
#include "civ3/game/biq/experience.h"
#include "civ3/game/biq/flavor.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/biq/map_objects.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/biq/world_size.h"
#include "civ3/game/fighter.h"
#include "civ3/game/map.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"

namespace civ3 {

// The VER# record, the first of a BIQ file, which the loader reads into the
// scenario as it is in the file from its length on.
struct BiqVersion {
	uint32_t unread;                   // 0x000, of the record's length, the bytes not read
	uint32_t unknown_4;                // 0x004
	uint32_t unknown_8;                // 0x008
	uint32_t major;                    // 0x00c, 2 to 12
	uint32_t minor;                    // 0x010
	FixedString<640> description;      // 0x014
	FixedString<64> title;             // 0x294
	CIV3_FIELDS(unread, unknown_4, unknown_8, major, minor, description, title)
};
static_assert(offsetof(BiqVersion, unknown_4) == 0x004);
static_assert(offsetof(BiqVersion, unknown_8) == 0x008);
static_assert(offsetof(BiqVersion, major) == 0x00c);
static_assert(offsetof(BiqVersion, minor) == 0x010);
static_assert(offsetof(BiqVersion, description) == 0x014);
static_assert(offsetof(BiqVersion, title) == 0x294);
static_assert(sizeof(BiqVersion) == 0x2d4);

// The start of a BIQ file (after DCL decompression), where it is in guest
// memory: a saved game's copy, or the scenario writer's file mapped. The
// loader reads it field by field with fread.
struct BiqHeader {
	uint32_t magic;                    // 0x00, Scenario::magic_bic, magic_bicx or magic_bicq
	uint32_t section;                  // 0x04, "VER#"
	int32_t count;                     // 0x08, 1
	uint32_t length;                   // 0x0c, the record's: 0x2d0
	uint8_t version_fields[0x2d0];     // 0x10, BiqVersion from its unknown_4 on
	CIV3_FIELDS(magic, section, count, length)

	// The record as the scenario keeps it: from the length on, it is the same.
	BiqVersion* version() const { return civ3::member_at<BiqVersion*>(*this, static_cast<uint32_t>(offsetof(BiqHeader, length))); }
};
static_assert(offsetof(BiqHeader, section) == 0x04);
static_assert(offsetof(BiqHeader, count) == 0x08);
static_assert(offsetof(BiqHeader, length) == 0x0c);
static_assert(offsetof(BiqHeader, version_fields) == 0x10);
static_assert(sizeof(BiqHeader) == 0x2e0);

// The scenario object, 0x24f68 to 0x24f88 bytes. Its fields are declared up
// to the start of the map, which it holds to its end. The section counts are
// signed, and each array is the count's records, or null. The records have
// their fields as in the file (civ3/include/civ3/game/biq/), and so do the
// GAME and RULE objects. Most readers keep what is left of a record's length
// at its start as they read the fields (a field only while enough is left),
// GOVT's, TERR's and RACE's further in, and those of the map's sections and
// GAME's in their file's argument slot.
struct ScenarioBase : DataIO {
	static constexpr bool partial = true;

	// The DataIO base: 0x0000, "BIC ": the saved game's record of 0x124 to 0x32f
	const DataIO& io() const { return *this; }
	ScenarioBase();
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint32_t write(void*) override;
	uint32_t read(void*) override;
	uint32_t record_size() override;
	uint8_t rules_kind;                // 0x001c, the default rules it has: 1 conquests.biq's, 2 civ3F.bix's, 0 others
	uint8_t default_rules_kind;        // 0x001d, the rules_kind of the default rules the load sequence loaded last
	uint8_t loaded;                    // 0x001e, the last load sequence's load succeeded
	FixedString<0x104> rules_file;     // 0x001f, the default rules' file instead of rules_kind's, or empty
	uint8_t pad0[0x124 - 0x123];
	uint32_t biq_size;                 // 0x0124, the BIQ data's bytes
	FixedString<0x104> path;           // 0x0128, the scenario's folder: its file without the extension
	FixedString<0x104> file;           // 0x022c, the scenario's file, which set_folder sets the folder from
	uint8_t path_changed;              // 0x0330, set_folder (or a saved game's record) changed the folder
	uint8_t unknown_331;               // 0x0331, set while a saved game's scenario loads, cleared after default rules
	uint8_t from_saved_game;           // 0x0332, set while the "BIC " record's read loads a saved game's scenario
	FixedString<0x104> civ3_folder;    // 0x0333, Civilization III's, with a '\' at its end: empty until it is asked for
	FixedString<0x104> ptw_folder;     // 0x0437, Play the World's, the same
	uint8_t pad3[0x63f - 0x53b];
	FixedString<0x104> load_path;      // 0x063f, the file the loader reads
	FixedString<0x104> found;          // 0x0743, the resolver's result: where it found a file, or the file's name
	uint8_t pad4[0x848 - 0x847];
	uint32_t sections_loaded[5];       // 0x0848, by the bits of the loader's request mask
	int32_t default_citizen;           // 0x085c, the last CTZN record whose first field is set
	int32_t lowest_culture_ratio;      // 0x0860, the lowest CULT ratio_percent, 0 before the CULT records are read
	int32_t lowest_culture_ratio_index; // 0x0864, its record's index, -1 before
	int32_t default_government;        // 0x0868, the last GOVT record that is_default, else 0
	int32_t first_human_player;        // 0x086c, the first LEAD record that is human, or -1 without records
	int32_t dated_tech_count;          // 0x0870, the TECH records whose era is not -1
	int32_t base_unit_type_count;      // 0x0874, the PRTO records that are no other's strategy
	int32_t building_count;            // 0x0878, BLDG
	int32_t city_count;                // 0x087c, CITY
	int32_t citizen_count;             // 0x0880, CTZN
	int32_t colony_count;              // 0x0884, CLNY
	int32_t culture_count;             // 0x0888, CULT
	int32_t difficulty_count;          // 0x088c, DIFF
	int32_t era_count;                 // 0x0890, ERAS: always 4
	int32_t espionage_count;           // 0x0894, ESPN
	int32_t experience_count;          // 0x0898, EXPR: always 4
	int32_t resource_count;            // 0x089c, GOOD
	int32_t government_count;          // 0x08a0, GOVT
	int32_t leader_count;              // 0x08a4, LEAD
	int32_t unit_type_count;           // 0x08a8, PRTO
	int32_t civilization_count;        // 0x08ac, RACE: at most 32
	int32_t start_location_count;      // 0x08b0, SLOC
	int32_t tech_count;                // 0x08b4, TECH
	int32_t worker_job_count;          // 0x08b8, TFRM
	int32_t terrain_count;             // 0x08bc, TERR: always 14
	int32_t unit_count;                // 0x08c0, UNIT
	int32_t world_size_count;          // 0x08c4, WSIZ
	int32_t transition_government;     // 0x08c8, the last GOVT record that is_transition, else -1
	BiqVersion version;         // 0x08cc, VER#
	uint8_t old_format;                // 0x0ba0, a version before 12.03, or 12 terrains
	uint8_t pad6[0xba4 - 0xba1];
	biq::Building* buildings;          // 0x0ba4
	biq::Citizen* citizens;            // 0x0ba8
	biq::City* cities;                 // 0x0bac
	biq::Colony* colonies;             // 0x0bb0
	biq::Culture* cultures;            // 0x0bb4
	biq::Difficulty* difficulties;     // 0x0bb8
	biq::Era* eras;                    // 0x0bbc
	biq::Espionage* espionage;         // 0x0bc0
	biq::Experience* experience;       // 0x0bc4
	biq::GameSetup game_setup;         // 0x0bc8, GAME
	biq::Civilization* civilizations;  // 0x3cc8
	biq::Resource* resources;          // 0x3ccc
	biq::Government* governments;      // 0x3cd0
	biq::Leader* leaders;              // 0x3cd4
	biq::UnitType* unit_types;         // 0x3cd8
	biq::Rules rules;                  // 0x3cdc, RULE
	biq::StartLocation* start_locations; // 0x3e14
	biq::Tech* techs;                  // 0x3e18
	biq::WorkerJob* worker_jobs;       // 0x3e1c
	biq::Terrain* terrains;            // 0x3e20
	biq::Unit* units;                  // 0x3e24
	biq::WorldSize* world_sizes;       // 0x3e28
	biq::Flavors* flavors;             // 0x3e2c, the FLAV section's object
	// The game's own, after the BIQ data (0x0000 to 0x3e2f, whose base
	// class has vtable 0x0066a654; the whole object's is 0x0066a63c).
	int32_t screen_width;              // 0x3e30, the run's arguments (scenario::run)
	int32_t screen_height;             // 0x3e34
	uint8_t map_zoomed;                // 0x3e38, from the preferences' MapZoom
	uint8_t pad7[0x3e3c - 0x3e39];
	CIV3_FIELDS(io, rules_kind, default_rules_kind, loaded, rules_file, biq_size, path, file, path_changed,
	            unknown_331, from_saved_game, civ3_folder, ptw_folder, load_path, found, sections_loaded,
	            default_citizen, lowest_culture_ratio, lowest_culture_ratio_index, default_government,
	            first_human_player,
	            dated_tech_count, base_unit_type_count, building_count, city_count, citizen_count, colony_count,
	            culture_count, difficulty_count, era_count, espionage_count, experience_count, resource_count,
	            government_count, leader_count, unit_type_count, civilization_count, start_location_count, tech_count,
	            worker_job_count, terrain_count, unit_count, world_size_count, transition_government, version,
	            old_format, buildings, citizens, cities, colonies, cultures, difficulties, eras, espionage, experience,
	            game_setup, civilizations, resources, governments, leaders, unit_types, rules, start_locations, techs,
	            worker_jobs, terrains, units, world_sizes, flavors, screen_width, screen_height, map_zoomed)
	CIV3_SAVE_FIELDS((biq_size, 0x124, 0x4), (path, 0x128, 0x104), (file, 0x22c, 0x104))

	// The magics a BIQ file can start with: the loader takes all three, and
	// the writer writes BICQ.
	static constexpr uint32_t magic_bic = civ3::fourcc("BIC ");
	static constexpr uint32_t magic_bicx = civ3::fourcc("BICX");
	static constexpr uint32_t magic_bicq = civ3::fourcc("BICQ");
};

// The global object: the BIQ data, then the battle and the map, which its
// constructor builds after the base's.
struct Scenario : ScenarioBase {
	Scenario();
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint8_t* explosion_palette;  // 0x3e3c, Art\ExplosionPalette.pcx's palette, which the interface's art loads
	Fighter fighter;            // 0x3e40, the battle (civ3/include/civ3/game/fighter.h)
	Map map;                    // 0x3e64
	CIV3_FIELDS(io, rules_kind, default_rules_kind, loaded, rules_file, biq_size, path, file, path_changed,
	            unknown_331, from_saved_game, civ3_folder, ptw_folder, load_path, found, sections_loaded,
	            default_citizen, lowest_culture_ratio, lowest_culture_ratio_index, default_government,
	            first_human_player,
	            dated_tech_count, base_unit_type_count, building_count, city_count, citizen_count, colony_count,
	            culture_count, difficulty_count, era_count, espionage_count, experience_count, resource_count,
	            government_count, leader_count, unit_type_count, civilization_count, start_location_count, tech_count,
	            worker_job_count, terrain_count, unit_count, world_size_count, transition_government, version,
	            old_format, buildings, citizens, cities, colonies, cultures, difficulties, eras, espionage, experience,
	            game_setup, civilizations, resources, governments, leaders, unit_types, rules, start_locations, techs,
	            worker_jobs, terrains, units, world_sizes, flavors, screen_width, screen_height, map_zoomed,
	            explosion_palette, fighter, map)
};

// The "BIC " record's block: from biq_size to the file's last byte.
inline constexpr SavedRange<Scenario> scenario_block = CIV3_SAVED(Scenario, biq_size, file);

namespace biq {
char* researcher_name(Scenario* s, uint32_t index);
void resources_resize(ScenarioBase* s, int32_t count);
uint32_t terrains_resize(ScenarioBase* s, int32_t count);
uint32_t unit_types_resize(ScenarioBase* s, int32_t count);
void resize_buildings(ScenarioBase* s, int32_t count);
uint32_t resize_cities(ScenarioBase* s, int32_t count);
void resize_citizens(ScenarioBase* s, int32_t count);
uint32_t resize_civilizations(ScenarioBase* s, int32_t count);
uint32_t resize_colonies(ScenarioBase* s, int32_t count);
Word resize_cultures(ScenarioBase* s, int32_t count);
Word resize_difficulties(ScenarioBase* s, int32_t count);
Word resize_eras(ScenarioBase* s, int32_t count);
Word resize_espionage(ScenarioBase* s, int32_t count);
Word resize_experience(ScenarioBase* s, int32_t count);
Word resize_governments(ScenarioBase* s, int32_t count);
uint32_t resize_leaders(ScenarioBase* s, int32_t count);
uint32_t resize_start_locations(ScenarioBase* s, int32_t count);
void resize_techs(ScenarioBase* s, int32_t count);
uint32_t resize_units(ScenarioBase* s, int32_t count);
Word resize_worker_jobs(ScenarioBase* s, int32_t count);
Word resize_world_sizes(ScenarioBase* s, int32_t count);
void find_lowest_culture_ratio(Scenario* s);
}

// Also in the tester, which keeps every address of the image at its
// distance from the others.

} // namespace civ3

