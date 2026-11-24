// The scenario's LEAD records, its players as the scenario sets them up. The
// game's players are another structure (civ3::Player), which the scenario's
// start from. The record's functions are in civ3/game/biq/leader.cpp.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3::biq {

// A kind of unit a player starts with, and how many.
struct StartUnitLayout {
	int32_t count;                     // 0x0, 1 from the setter
	int32_t unit_type;                 // 0x4, a PRTO index, -1 from the setter
};
static_assert(offsetof(StartUnitLayout, unit_type) == 0x4);
static_assert(sizeof(StartUnitLayout) == 0x8);

struct StartUnit : View<StartUnit, StartUnitLayout> {
	using View::View;
	CIV3_FIELDS(count, unit_type)
};

// The arrays are their counts', allocated by the setters (or the reader's
// copies of them), and freed by the destructor. Reset leaves `unread`.
struct LeaderLayout {
	uint32_t unread;                   // 0x00, of the record's length, the bytes not read
	int32_t custom_civ_data;           // 0x04
	int32_t human;                     // 0x08, reset's argument
	char name[40];                     // 0x0c, one field of the reader's; reset clears 40 bytes
	gaddr<StartUnit> start_units;      // 0x34, new StartUnit[start_unit_count]
	int32_t gender;                    // 0x38
	gaddr<int32_t> start_techs;        // 0x3c, TECH indices: new int[start_tech_count], -1 at first
	int32_t difficulty;                // 0x40, a DIFF index, or -2 [guess: the game's]
	int32_t initial_era;               // 0x44
	int32_t start_cash;                // 0x48
	int32_t government;                // 0x4c, a GOVT index or -1
	int32_t start_tech_count;          // 0x50
	int32_t start_unit_count;          // 0x54
	int32_t civ;                       // 0x58, a RACE index, or -3 from reset
	int32_t color;                     // 0x5c
	int32_t skip_first_turn;           // 0x60, 0 where the record ends before it or any field from difficulty on
	int32_t unknown_64;                // 0x64, 1 from reset, 0 before the reader reads it; below 1, difficulty 6 is -2
	uint8_t start_embassies;           // 0x68, 0 where the record ends before it
	uint8_t pad0[0x6c - 0x69];
};
static_assert(offsetof(LeaderLayout, custom_civ_data) == 0x04);
static_assert(offsetof(LeaderLayout, human) == 0x08);
static_assert(offsetof(LeaderLayout, name) == 0x0c);
static_assert(offsetof(LeaderLayout, start_units) == 0x34);
static_assert(offsetof(LeaderLayout, gender) == 0x38);
static_assert(offsetof(LeaderLayout, start_techs) == 0x3c);
static_assert(offsetof(LeaderLayout, difficulty) == 0x40);
static_assert(offsetof(LeaderLayout, initial_era) == 0x44);
static_assert(offsetof(LeaderLayout, start_cash) == 0x48);
static_assert(offsetof(LeaderLayout, government) == 0x4c);
static_assert(offsetof(LeaderLayout, start_tech_count) == 0x50);
static_assert(offsetof(LeaderLayout, start_unit_count) == 0x54);
static_assert(offsetof(LeaderLayout, civ) == 0x58);
static_assert(offsetof(LeaderLayout, color) == 0x5c);
static_assert(offsetof(LeaderLayout, skip_first_turn) == 0x60);
static_assert(offsetof(LeaderLayout, unknown_64) == 0x64);
static_assert(offsetof(LeaderLayout, start_embassies) == 0x68);
static_assert(sizeof(LeaderLayout) == 0x6c);

struct Leader : View<Leader, LeaderLayout> {
	using View::View;
	static constexpr uint32_t tag = fourcc("LEAD");
	CIV3_FIELDS(unread, custom_civ_data, human, name, start_units, gender, start_techs, difficulty, initial_era,
	            start_cash, government, start_tech_count, start_unit_count, civ, color, skip_first_turn, unknown_64,
	            start_embassies)

	// Reset's difficulty and civ, and the difficulty of a record whose
	// unknown_64 is below 1 that the reader turns into the first.
	static constexpr int32_t default_difficulty = -2;
	static constexpr int32_t default_civ = -3;
	static constexpr int32_t old_default_difficulty = 6;
};

namespace leader {

int32_t read(rc::Cpu& c, Leader r, gaddr<CrtFile> f);

// write(file): the record's length and fields (writer.h), as its reader
// reads them. Returns fseek's result.
int32_t write(rc::Cpu& c, Leader r, gaddr<CrtFile> file);

} // namespace leader

} // namespace civ3::biq

CIV3_NATIVE(thiscall, civ3::biq::leader::write, biq_leader_write);
CIV3_NATIVE(thiscall, civ3::biq::leader::read, biq_leader_read);
