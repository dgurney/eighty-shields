// The scenario's terrains, its TERR section: always 14 records, by the
// terrain types of the tiles (Tile's desert to ocean), whose fields are the
// file's from the record's length on. The readers, the write and the
// constructor are in civ3/game/biq/terrain.cpp.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3::biq {

// A terrain. The tiles read their yields, bonuses and movement cost of it,
// those of `landmark_*` for a landmark tile.
struct TerrainLayout {
	uint32_t resource_bits_borrowed;   // 0x00, 0 while `resource_bits` is the terrain's own, which it frees
	uint32_t unread;                   // 0x04, of the record's length, the bytes not read
	gaddr<uint8_t> resource_bits;      // 0x08, a bit per GOOD record that can appear on it, or null
	char name[32];                     // 0x0c
	char civilopedia_entry[32];        // 0x2c
	int32_t irrigation_bonus;          // 0x4c
	int32_t mining_bonus;              // 0x50
	int32_t road_bonus;                // 0x54
	int32_t defence_bonus;             // 0x58, in percent
	int32_t movement_cost;             // 0x5c
	int32_t resource_count;            // 0x60, the bits of `resource_bits`
	int32_t food;                      // 0x64
	int32_t shields;                   // 0x68
	int32_t commerce;                  // 0x6c
	int32_t worker_job;                // 0x70, -1 or another index [guess: a TFRM record's]
	int32_t pollution_effect;          // 0x74, -1 or another index [guess: a TERR record's]
	uint8_t allow_cities;              // 0x78
	uint8_t allow_colonies;            // 0x79
	uint8_t impassable;                // 0x7a
	uint8_t impassable_by_wheeled;     // 0x7b
	uint8_t allow_airfields;           // 0x7c
	uint8_t allow_forts;               // 0x7d
	uint8_t allow_outposts;            // 0x7e
	uint8_t allow_radar_towers;        // 0x7f
	int32_t unknown_80;                // 0x80, 3 in conquests.biq
	uint8_t landmark_enabled;          // 0x84
	uint8_t pad0[3];
	int32_t landmark_food;             // 0x88
	int32_t landmark_shields;          // 0x8c
	int32_t landmark_commerce;         // 0x90
	int32_t landmark_irrigation_bonus; // 0x94
	int32_t landmark_mining_bonus;     // 0x98, the writer writes it again after the landmark's names
	int32_t landmark_road_bonus;       // 0x9c
	int32_t landmark_movement_cost;    // 0xa0
	int32_t landmark_defence_bonus;    // 0xa4
	char landmark_name[32];            // 0xa8
	char landmark_civilopedia_entry[32]; // 0xc8
	uint32_t flags;                    // 0xe8, by Terrain::Flags
	int32_t disease_strength;          // 0xec
};
// Original TerrainLayout.unread = 0x04.
// Original TerrainLayout.resource_bits = 0x08.
// Original TerrainLayout.name = 0x0c.
// Original TerrainLayout.civilopedia_entry = 0x2c.
// Original TerrainLayout.irrigation_bonus = 0x4c.
// Original TerrainLayout.mining_bonus = 0x50.
// Original TerrainLayout.road_bonus = 0x54.
// Original TerrainLayout.defence_bonus = 0x58.
// Original TerrainLayout.movement_cost = 0x5c.
// Original TerrainLayout.resource_count = 0x60.
// Original TerrainLayout.food = 0x64.
// Original TerrainLayout.shields = 0x68.
// Original TerrainLayout.commerce = 0x6c.
// Original TerrainLayout.worker_job = 0x70.
// Original TerrainLayout.pollution_effect = 0x74.
// Original TerrainLayout.allow_cities = 0x78.
// Original TerrainLayout.impassable = 0x7a.
// Original TerrainLayout.impassable_by_wheeled = 0x7b.
// Original TerrainLayout.allow_airfields = 0x7c.
// Original TerrainLayout.allow_radar_towers = 0x7f.
// Original TerrainLayout.unknown_80 = 0x80.
// Original TerrainLayout.landmark_enabled = 0x84.
// Original TerrainLayout.landmark_food = 0x88.
// Original TerrainLayout.landmark_shields = 0x8c.
// Original TerrainLayout.landmark_commerce = 0x90.
// Original TerrainLayout.landmark_irrigation_bonus = 0x94.
// Original TerrainLayout.landmark_mining_bonus = 0x98.
// Original TerrainLayout.landmark_road_bonus = 0x9c.
// Original TerrainLayout.landmark_movement_cost = 0xa0.
// Original TerrainLayout.landmark_defence_bonus = 0xa4.
// Original TerrainLayout.landmark_name = 0xa8.
// Original TerrainLayout.landmark_civilopedia_entry = 0xc8.
// Original TerrainLayout.flags = 0xe8.
// Original TerrainLayout.disease_strength = 0xec.
// Original TerrainLayout size = 0xf0.
struct Terrain : View<Terrain, TerrainLayout> {
	using View::View;
	static constexpr uint32_t tag = fourcc("TERR");
	CIV3_FIELDS(resource_bits_borrowed, unread, resource_bits, name, civilopedia_entry, irrigation_bonus,
	            mining_bonus, road_bonus, defence_bonus, movement_cost, resource_count, food, shields, commerce,
	            worker_job, pollution_effect, allow_cities, allow_colonies, impassable, impassable_by_wheeled,
	            allow_airfields, allow_forts, allow_outposts, allow_radar_towers, unknown_80, landmark_enabled,
	            landmark_food, landmark_shields, landmark_commerce, landmark_irrigation_bonus,
	            landmark_mining_bonus, landmark_road_bonus, landmark_movement_cost, landmark_defence_bonus,
	            landmark_name, landmark_civilopedia_entry, flags, disease_strength)

	// The bits of `flags`; the others are what the file has.
	enum Flags : uint32_t {
		impassable_flag = 0x1,
		impassable_by_wheeled_flag = 0x2,
		causes_disease = 0x4,
		// A city with the building that cures disease (its flag 8) is spared it
		// [guess: an aqueduct].
		disease_cured = 0x8,
	};

	// The records by index, as the 14 of every scenario are.
	enum Index : uint32_t {
		desert, plains, grassland, tundra, flood_plain, hills, mountains, forest, jungle, marsh, volcano, coast,
		sea, ocean, count
	};
	// The disease strength of a record that has none in the file.
	static constexpr int32_t default_disease_strength = 50;
};

namespace terrain {

int32_t read(rc::Cpu& c, Terrain t, gaddr<CrtFile> stream);

// write(file): the record's length and fields (writer.h), as its reader
// reads them. Returns fseek's result.
int32_t write(rc::Cpu& c, Terrain t, gaddr<CrtFile> file);
// Whether it has its bits of the resources that can appear on it.
bool has_resource_bits(rc::Cpu& c, Terrain t);
// Its disease (0x005e8d10, 0x005e8d50 and 0x005e8d70): whether it causes
// it (1 or 0), its strength, and whether the cure spares its cities.
int32_t causes_disease(rc::Cpu& c, Terrain t);
int32_t disease_strength(rc::Cpu& c, Terrain t);
int32_t disease_cured(rc::Cpu& c, Terrain t);
// Its name and its landmark's name, in place.
gaddr<const char> name(rc::Cpu& c, Terrain t);
gaddr<const char> landmark_name(rc::Cpu& c, Terrain t);

} // namespace terrain

} // namespace civ3::biq

CIV3_NATIVE(thiscall, civ3::biq::terrain::write, terrain_write);
CIV3_NATIVE(thiscall, civ3::biq::terrain::has_resource_bits, terrain_has_resource_bits);
CIV3_NATIVE(thiscall, civ3::biq::terrain::causes_disease, terrain_causes_disease);
CIV3_NATIVE(thiscall, civ3::biq::terrain::disease_strength, terrain_disease_strength);
CIV3_NATIVE(thiscall, civ3::biq::terrain::disease_cured, terrain_disease_cured);
CIV3_NATIVE(thiscall, civ3::biq::terrain::name, terrain_name);
CIV3_NATIVE(thiscall, civ3::biq::terrain::landmark_name, terrain_landmark_name);
CIV3_NATIVE(thiscall, civ3::biq::terrain::read, terrain_read);
