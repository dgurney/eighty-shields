// The scenario's map sections that put things on the map: CITY, CLNY, SLOC
// and UNIT. Their readers keep what is left of a record's length in a local,
// so their records start with a field. The arrays are allocated with a count
// before them, as new[] of objects with a destructor, and each record
// constructed by reset. Their writes (writer.h) are native, beside the
// readers; no caller in the game writes these sections: the save's and the
// network transfer's masks leave them out.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3::biq {

// A city of the scenario: its buildings are an array of the count's,
// allocated by the setter (or the reader's copy of it), -1 at first.
struct CityLayout {
	uint8_t has_walls;                 // 0x00
	uint8_t has_palace;                // 0x01
	char name[24];                     // 0x02
	uint8_t pad0[0x1c - 0x1a];
	int32_t owner_type;                // 0x1c, 2 from reset [guess: a civilization's]
	gaddr<int32_t> buildings;          // 0x20, BLDG indices: new int[building_count]
	int32_t culture;                   // 0x24
	int32_t building_count;            // 0x28
	int32_t owner;                     // 0x2c
	int32_t size;                      // 0x30, 1 from reset
	int32_t x;                         // 0x34, -1 from reset
	int32_t y;                         // 0x38, -1 from reset
	int32_t city_level;                // 0x3c [guess: town, city or metropolis]
	int32_t border_level;              // 0x40, 1 from reset
	int32_t use_auto_name;             // 0x44
};
static_assert(offsetof(CityLayout, has_palace) == 0x01);
static_assert(offsetof(CityLayout, name) == 0x02);
static_assert(offsetof(CityLayout, owner_type) == 0x1c);
static_assert(offsetof(CityLayout, buildings) == 0x20);
static_assert(offsetof(CityLayout, culture) == 0x24);
static_assert(offsetof(CityLayout, building_count) == 0x28);
static_assert(offsetof(CityLayout, owner) == 0x2c);
static_assert(offsetof(CityLayout, size) == 0x30);
static_assert(offsetof(CityLayout, x) == 0x34);
static_assert(offsetof(CityLayout, y) == 0x38);
static_assert(offsetof(CityLayout, city_level) == 0x3c);
static_assert(offsetof(CityLayout, border_level) == 0x40);
static_assert(offsetof(CityLayout, use_auto_name) == 0x44);
static_assert(sizeof(CityLayout) == 0x48);

struct City : View<City, CityLayout> {
	using View::View;
	static constexpr uint32_t tag = fourcc("CITY");
	CIV3_FIELDS(has_walls, has_palace, name, owner_type, buildings, culture, building_count, owner, size, x, y,
	            city_level, border_level, use_auto_name)
};

// A colony, airfield, radar tower or outpost of the scenario.
struct ColonyLayout {
	int32_t owner_type;                // 0x00, 2 from reset [guess: a civilization's]
	int32_t owner;                     // 0x04
	int32_t x;                         // 0x08, -1 from reset
	int32_t y;                         // 0x0c, -1 from reset
	int32_t improvement;               // 0x10 [guess: colony, airfield, radar tower or outpost]
};
static_assert(offsetof(ColonyLayout, owner) == 0x04);
static_assert(offsetof(ColonyLayout, x) == 0x08);
static_assert(offsetof(ColonyLayout, y) == 0x0c);
static_assert(offsetof(ColonyLayout, improvement) == 0x10);
static_assert(sizeof(ColonyLayout) == 0x14);

struct Colony : View<Colony, ColonyLayout> {
	using View::View;
	static constexpr uint32_t tag = fourcc("CLNY");
	CIV3_FIELDS(owner_type, owner, x, y, improvement)
};

// A player's starting location.
struct StartLocationLayout {
	int32_t owner_type;                // 0x00, 0 from reset
	int32_t owner;                     // 0x04
	int32_t x;                         // 0x08, -1 from reset
	int32_t y;                         // 0x0c, -1 from reset
};
static_assert(offsetof(StartLocationLayout, owner) == 0x04);
static_assert(offsetof(StartLocationLayout, x) == 0x08);
static_assert(offsetof(StartLocationLayout, y) == 0x0c);
static_assert(sizeof(StartLocationLayout) == 0x10);

struct StartLocation : View<StartLocation, StartLocationLayout> {
	using View::View;
	static constexpr uint32_t tag = fourcc("SLOC");
	CIV3_FIELDS(owner_type, owner, x, y)
};

// A unit of the scenario.
struct UnitLayout {
	char name[32];                     // 0x00, the name of a file before 11.07, which its reader moves to custom_name
	int32_t owner_type;                // 0x20, 1 from reset
	int32_t experience;                // 0x24, an EXPR index, 1 from reset
	int32_t owner;                     // 0x28, 75 from reset
	int32_t unit_type;                 // 0x2c, a PRTO index
	int32_t ai_strategy;               // 0x30, -1 from reset
	int32_t x;                         // 0x34, -1 from reset
	int32_t y;                         // 0x38, -1 from reset
	char custom_name[57];              // 0x3c
	uint8_t pad0[0x78 - 0x75];
	int32_t use_civ_king;              // 0x78
};
static_assert(offsetof(UnitLayout, owner_type) == 0x20);
static_assert(offsetof(UnitLayout, experience) == 0x24);
static_assert(offsetof(UnitLayout, owner) == 0x28);
static_assert(offsetof(UnitLayout, unit_type) == 0x2c);
static_assert(offsetof(UnitLayout, ai_strategy) == 0x30);
static_assert(offsetof(UnitLayout, x) == 0x34);
static_assert(offsetof(UnitLayout, y) == 0x38);
static_assert(offsetof(UnitLayout, custom_name) == 0x3c);
static_assert(offsetof(UnitLayout, use_civ_king) == 0x78);
static_assert(sizeof(UnitLayout) == 0x7c);

struct Unit : View<Unit, UnitLayout> {
	using View::View;
	static constexpr uint32_t tag = fourcc("UNIT");
	CIV3_FIELDS(name, owner_type, experience, owner, unit_type, ai_strategy, x, y, custom_name, use_civ_king)

	// Reset's owner [what it stands for: not known].
	static constexpr int32_t default_owner = 75;
};

// Each write(file): the record's length and fields (writer.h), as its reader
// reads them. Returns fseek's result.
namespace city {
int32_t read(rc::Cpu& c, City r, gaddr<CrtFile> file);
// The buildings where the count is not 0 and the city has them, count * 4
// bytes (wrapping).
int32_t write(rc::Cpu& c, City r, gaddr<CrtFile> file);
// Whether the city's buildings hold the BLDG index.
bool has_building(rc::Cpu& c, City r, int32_t building);
} // namespace city

namespace colony {
int32_t read(rc::Cpu& c, Colony r, gaddr<CrtFile> file);
int32_t write(rc::Cpu& c, Colony r, gaddr<CrtFile> file);
} // namespace colony

namespace start_location {
int32_t read(rc::Cpu& c, StartLocation r, gaddr<CrtFile> file);
int32_t write(rc::Cpu& c, StartLocation r, gaddr<CrtFile> file);
} // namespace start_location

namespace unit {
int32_t read(rc::Cpu& c, Unit r, gaddr<CrtFile> file);
int32_t write(rc::Cpu& c, Unit r, gaddr<CrtFile> file);
} // namespace unit

} // namespace civ3::biq

CIV3_NATIVE(thiscall, civ3::biq::city::write, biq_city_write);
CIV3_NATIVE(thiscall, civ3::biq::city::has_building, biq_city_has_building);
CIV3_NATIVE(thiscall, civ3::biq::colony::write, biq_colony_write);
CIV3_NATIVE(thiscall, civ3::biq::start_location::write, biq_start_location_write);
CIV3_NATIVE(thiscall, civ3::biq::unit::write, biq_unit_write);
CIV3_NATIVE(thiscall, civ3::biq::city::read, biq_city_read);
CIV3_NATIVE(thiscall, civ3::biq::colony::read, biq_colony_read);
CIV3_NATIVE(thiscall, civ3::biq::start_location::read, biq_start_location_read);
CIV3_NATIVE(thiscall, civ3::biq::unit::read, biq_unit_read);
