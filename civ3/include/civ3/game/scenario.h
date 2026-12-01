// The scenario: the rules and setup that a .biq file holds (or the game's
// conquests.biq), as the loader keeps them. The game has one,
// a static object; a saved game embeds its BIQ data. The map is part of it.
#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/word.h"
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
#include "civ3/exe_names.h"
#include "civ3/classes.h"

namespace civ3 {

struct GameState;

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

	// VER#'s record reset: none of it read, the version 12.8, an empty
	// description and title (unknown_4 is left as it is).
	void reset();
	// VER#'s record from `file`: its length, then each field while what is left
	// of it holds the field (after the first, with exactly 4 left, the major
	// version rather than the next field), and a seek past the rest.
	void read(CrtFile* file);
	// VER#'s record to `file`: its length, its fields after it, and then the
	// length again, at its place, as the sum of what fwrite wrote of them
	// (writer.h). Returns fseek's result.
	int32_t write(CrtFile* file);

	// VER#'s title (0x0059b5a0), as strncpy keeps its first 63 bytes.
	void set_title(const char* title);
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
	// The record as the scenario keeps it, from its length (0x2d0, which
	// `unread` holds) on.
	BiqVersion version;                // 0x0c
	CIV3_FIELDS(magic, section, count, version)
};
static_assert(offsetof(BiqHeader, section) == 0x04);
static_assert(offsetof(BiqHeader, count) == 0x08);
static_assert(offsetof(BiqHeader, version) == 0x0c);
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
	explicit ScenarioBase(GameState&);
	// The BIQ data's destructor (0x004c9340), which the whole object's
	// inlines: the BIQ data's reset, its temporary files removed, RULE's and
	// GAME's ends and its DataIO's; its deleting destructor (0x004c94c0) is
	// slot 0 of its vtable.
	~ScenarioBase() override;
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	// The "BIC " record's write (bytes): the record of the scenario's 0x124 to
	// 0x32f (biq_size, the folder and the file) at `bytes`, the BIQ data after
	// it (save_to_stream), then the record again, with biq_size the data's.
	// The bytes of both, or 0 where the record cannot be written.
	uint32_t write(GameState&, void*) override;
	// The "BIC " record's read (bytes): the record at `bytes`, then the BIQ
	// data after it loaded (load_from_stream), with path_changed whether the
	// folder differs from the one before, without case. The default rules'
	// kind stays where the record was whole and the scenario had one, or where
	// the load loaded the default rules again, and is 0 otherwise. The bytes
	// of both.
	uint32_t read(GameState&, void*) override;
	// The "BIC " record's size (0x0059a270): its block from biq_size to the
	// file's name, with its header, and the BIQ data's bytes.
	uint32_t record_size(GameState&) override;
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

	void resources_resize(int32_t count);
	uint32_t terrains_resize(int32_t count);
	uint32_t unit_types_resize(int32_t count);
	void resize_buildings(int32_t count);
	uint32_t resize_cities(int32_t count);
	void resize_citizens(int32_t count);
	uint32_t resize_civilizations(int32_t count);
	uint32_t resize_colonies(int32_t count);
	Word resize_cultures(int32_t count);
	Word resize_difficulties(int32_t count);
	Word resize_eras(int32_t count);
	Word resize_espionage(int32_t count);
	Word resize_experience(int32_t count);
	Word resize_governments(int32_t count);
	uint32_t resize_leaders(int32_t count);
	uint32_t resize_start_locations(int32_t count);
	void resize_techs(int32_t count);
	uint32_t resize_units(int32_t count);
	Word resize_worker_jobs(int32_t count);
	Word resize_world_sizes(int32_t count);

	// The BIQ data emptied (0x005940f0): no folder, every section's array and
	// count none, FLAV's object made anew, GAME and RULE reset, VER# 12.8
	// without a description or title, no section loaded, and no default rules.
	void set_up(GameState&);
	// FLAV's object deleted and made anew (0x00595a70), or none where the
	// allocation fails.
	void renew_flavors(GameState&);

	void set_folder(const char* path);
};

// The global object: the BIQ data, then the battle and the map, which its
// constructor builds after the base's.
struct Scenario : ScenarioBase {
	explicit Scenario(GameState&);
	// Its destructor (0x004c9500), which only the game's own exit reaches
	// (static_destroy, through atexit): the map's (its renderer, landmasses,
	// DataIO and base) as a member's, then the BIQ data's; the deleting
	// destructor of the whole object (0x004c94e0) is slot 0 of its vtable.
	~Scenario() override = default;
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

	// The sections of an array of records: CITY, CLNY, LEAD, RACE, SLOC, TECH,
	// TERR, TFRM, UNIT and WSIZ, the scenario's count of them, read again
	// before each record.
	void write_cities(CrtFile* file);
	void write_colonies(CrtFile* file);
	void write_leaders(CrtFile* file);
	// The rules' sections (civ3/game/biq/building.cpp, government.cpp,
	// civilization.cpp, unit_type.cpp, terrain.cpp and sections.cpp): the tag
	// and count, the array resized to the count (TERR's to 14 and TFRM's to 13
	// whatever it is), each record read, and what files before some version
	// lack set up.
	void read_buildings(CrtFile* file);
	void write_civilizations(CrtFile* file);
	void read_difficulties(CrtFile* file);
	void write_start_locations(CrtFile* file);
	void read_espionage(CrtFile* file);
	void write_techs(CrtFile* file);
	void read_governments(CrtFile* file);
	void write_terrains(CrtFile* file);
	void read_unit_types(CrtFile* file);
	void write_worker_jobs(CrtFile* file);
	void read_civilizations(CrtFile* file);
	void write_units(CrtFile* file);
	void read_rules(CrtFile* file);
	void write_world_sizes(CrtFile* file);
	void read_terrains(CrtFile* file);
	void read_worker_jobs(GameState&, CrtFile* file);
	void read_world_sizes(CrtFile* file);
	// GAME: a count of 1 and the scenario's GAME object.
	void write_game_setup(CrtFile* file);
	// The players' and the units' (civ3/game/biq/sections.cpp).
	void read_leaders(CrtFile* file);
	// The load sequence (path, mask): the words of sections_loaded that the mask
	// has cleared, and with word 2 the players and the GAME section reset, with
	// word 1 the map's records; the file exploded, as a BIQ file is, and loaded;
	// then, for a scenario without rules, the default rules loaded (but where
	// the scenario is their file), or its file's sum compared with
	// conquests.mb's, and the first human player moved to the first place. An
	// error box for each result but 0 and 1; the scenario's GAME name from the
	// file's name for those. The loader's result, or 5 where a file of default
	// rules has none.
	int32_t load_sequence(GameState&, const char* path, const uint32_t* mask);
	void read_units(CrtFile* file);
	// The map's, from the game's map: WCHR's world settings and WMAP's map, a
	// count of 1 each; TILE's tiles, as many as the map's tile_count; CONT's
	// landmasses, as many as map::continent_count, each read again before each
	// record.
	void write_world_characteristics(GameState&, CrtFile* file);
	void write_world_map(GameState&, CrtFile* file);
	void write_tiles(GameState&, CrtFile* file);
	void write_continents(GameState&, CrtFile* file);
	// The loader (path, mask): the file at `path` read into the scenario, the
	// sections that the mask has (and VER#) by their readers, each other one
	// skipped by its records' lengths. 0, or 2 for a file shorter than its
	// magic, 3 for one too large, 4 for a bad magic, 6 where it cannot be
	// opened and 7 for a major version outside 2 to 12, which ends the reading.
	int32_t load_file(GameState&, const char* path, const uint32_t* mask);
	// The map's (civ3/game/biq/map_sections.cpp), into the game's map, which the
	// records' readers read into: WCHR's world settings, WMAP's
	// size and wrapping after the map's defaults, TILE's tiles after the map
	// allocates them, CONT's landmasses one at a time through a local record.
	// WCHR's and WMAP's read a count that nothing uses: their record is one.
	void read_world_characteristics(GameState&, CrtFile* file);
	void read_world_map(GameState&, CrtFile* file);
	bool read_tiles(GameState&, CrtFile* file, bool check_dimensions);
	void read_continents(GameState&, CrtFile* file);
	// The Adler-32 of the file at `path` (paths::file_adler32), which the load
	// sequence compares with conquests.mb's.
	uint32_t file_adler32(const char* path);
	// The writer (path, mask): the file at `path` written anew, "BICQ", VER#
	// with the version 12.8, then the sections that the mask has, in the
	// original's order; biq_size the file's length. The mask's LEAD bit is
	// cleared where the scenario has no LEAD records or no human player. 0, or 6
	// where the file cannot be opened. Only the mask's first three words are
	// read.
	int32_t write_file(GameState&, const char* path, uint32_t* mask);
	// The scenario written to bic__out.tmp (the rules, unless the default rules
	// are those the scenario loaded last, GAME and LEAD), and biq_size bytes of
	// the file copied to `to`. biq_size, or 0 where the file cannot be written,
	// opened or mapped.
	uint32_t save_to_stream(GameState&, uint8_t* to);
	// biq_size bytes from `from` written to bic__in_.tmp, which the scenario
	// loader then loads with the same mask, unknown_331 set. biq_size, or 0
	// where the file cannot be made at that size or mapped, or the loader fails.
	uint32_t load_from_stream(GameState&, const uint8_t* from);
	char* researcher_name(uint32_t index);
	void find_lowest_culture_ratio();

	// 0x0059a020
	void start_locations_from_tiles(GameState&);
	// set_up, then the load sequence of `path` and `mask` (0x0059b480).
	int32_t reload(GameState&, const char* path, const uint32_t* mask);
	// The interface's art and texts read anew after a load (0x0059a760), under
	// the wait cursor and the progress bar's thirteen steps, after the BIQ file
	// is written; `keep`, the Civilopedia's read's last argument.
	void load_art(GameState&, bool keep);
	// The default rules loaded (0x0059b200), where they are not the current
	// ones or the scenario names a rules file; `with_third`, the mask's third
	// word. Answers the load sequence's result, 0 without a load.
	int32_t load_default(GameState&, bool with_third);
	// A scenario loaded (0x0059b030): `path`, or the one the scenario screen
	// chooses where it is none or empty (which Latest Scenario* keeps), in its
	// folder unless a saved game's record gave it (found from `folder` where
	// that is given); `screen_arg` is the screen's constructor's argument.
	// Answers the load sequence's result, 1 where nothing was chosen.
	int32_t load(GameState&, const char* path, const char* folder, const uint32_t* mask, uint32_t screen_arg);
	// The LEAD records of players `a` and `b` swapped, and the map's objects of
	// each the other's (0x00599cf0; the load sequence's move of the first human
	// player to the first).
	void swap_players(int32_t a, int32_t b);
	// The LEAD records cut to the playable civilizations and the map's count of
	// civilizations kept to them (0x00599ef0, a new game's).
	void set_up_leaders(GameState&);
	// The game's run (0x004c9170), WinMain's once the engine is up: the screen's
	// size kept, the start-up (Scenario::start_up) and, unless it failed, the
	// game's loop from `quick_start`; then the interface's art and texts freed,
	// the main screen's scroll speed saved, the map emptied and the explosions'
	// palette freed.
	void run(GameState&, int32_t width, int32_t height, int32_t quick_start);
	// A section's record by its tag and index (civ3/game/scenario_records.cpp):
	// its address to `out` (none past the count or for an index below 0), and
	// the section's count (1 for a section of one record, -1 for an unknown
	// tag).
	int32_t record(GameState&, uint32_t tag, int32_t index, void** out);
	// A start location added at the end of the scenario's, a copy of `from`.
	void add_start_location(biq::StartLocation* from);

	// The Civ3 and PTW install folders, each found on first use and kept in
	// its field, with a '\' at the end.
	char* get_civ3_folder();
	char* get_ptw_folder();
	// Locates a scenario file matching path's Adler-32 across scenario search folders.
	void find_folder(const char* path);
	// Resolves name across scenario, current, PTW, and base Civ3 folders into scenario.found().
	char* resolve(GameState&, const char* name, bool fatal);

	// The scenario's last load marked as failed (0x0059a260), as a load that
	// fails leaves it.
	void clear_loaded();

	// The start-up (0x004c8da0): the start-up's folders, language, labels and
	// fonts (startup_init), and true where that failed; else the preferences'
	// new-game setup and MapZoom, the sound set up unless Shift is held or the
	// preferences' NoSound is set, the screens' start-up (civ3/ui/screens_start_up.h)
	// and the map's renderer over the screen; the lists by id of the units,
	// the tiles' units, the cities, colonies, airbases and radar towers made
	// anew of 100 empty slots each, the outposts' and the victory locations'
	// by their own reset; what the advisors say; each player's index; and the
	// flavours' reset. False.
	bool start_up(GameState&);

	bool type_art_path(GameState&, int32_t type, int32_t era, char* output, int32_t player);
	bool animation_path(GameState&, Unit* u, int32_t era, char* output, int32_t player);
};

// The "BIC " record's block: from biq_size to the file's last byte.
inline constexpr SavedRange<Scenario> scenario_block = CIV3_SAVED(Scenario, biq_size, file);

namespace biq {
}

// Also in the tester, which keeps every address of the image at its
// distance from the others.

} // namespace civ3

