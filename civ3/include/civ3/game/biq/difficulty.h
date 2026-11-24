// The scenario's DIFF records, the difficulty levels, as their reader reads
// them from the file.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3::biq {

struct DifficultyLayout {
	uint32_t unread;                   // 0x00, of the record's length, the bytes not read
	char name[64];                     // 0x04
	int32_t content_citizens;          // 0x44
	int32_t max_government_transition; // 0x48
	int32_t ai_defensive_start_units;  // 0x4c
	int32_t ai_offensive_start_units;  // 0x50
	int32_t extra_start_unit_1;        // 0x54
	int32_t extra_start_unit_2;        // 0x58
	int32_t additional_free_support;   // 0x5c
	int32_t bonus_per_city;            // 0x60
	int32_t barbarian_attack_bonus;    // 0x64
	int32_t cost_factor;               // 0x68, 1 from the constructor
	int32_t optimal_cities_percent;    // 0x6c, 100 from the constructor
	int32_t ai_trade_rate;             // 0x70, 100 from the constructor
	int32_t corruption_percent;        // 0x74, 100 from the constructor
	int32_t quelled_citizens;          // 0x78, 1 from the constructor
};
static_assert(offsetof(DifficultyLayout, name) == 0x04);
static_assert(offsetof(DifficultyLayout, content_citizens) == 0x44);
static_assert(offsetof(DifficultyLayout, max_government_transition) == 0x48);
static_assert(offsetof(DifficultyLayout, ai_defensive_start_units) == 0x4c);
static_assert(offsetof(DifficultyLayout, ai_offensive_start_units) == 0x50);
static_assert(offsetof(DifficultyLayout, extra_start_unit_1) == 0x54);
static_assert(offsetof(DifficultyLayout, extra_start_unit_2) == 0x58);
static_assert(offsetof(DifficultyLayout, additional_free_support) == 0x5c);
static_assert(offsetof(DifficultyLayout, bonus_per_city) == 0x60);
static_assert(offsetof(DifficultyLayout, barbarian_attack_bonus) == 0x64);
static_assert(offsetof(DifficultyLayout, cost_factor) == 0x68);
static_assert(offsetof(DifficultyLayout, optimal_cities_percent) == 0x6c);
static_assert(offsetof(DifficultyLayout, ai_trade_rate) == 0x70);
static_assert(offsetof(DifficultyLayout, corruption_percent) == 0x74);
static_assert(offsetof(DifficultyLayout, quelled_citizens) == 0x78);
static_assert(sizeof(DifficultyLayout) == 0x7c);

struct Difficulty : View<Difficulty, DifficultyLayout> {
	using View::View;
	static constexpr uint32_t tag = fourcc("DIFF");
	CIV3_FIELDS(unread, name, content_citizens, max_government_transition, ai_defensive_start_units,
	            ai_offensive_start_units, extra_start_unit_1, extra_start_unit_2, additional_free_support,
	            bonus_per_city, barbarian_attack_bonus, cost_factor, optimal_cities_percent, ai_trade_rate,
	            corruption_percent, quelled_citizens)
};

namespace difficulty {

int32_t read(rc::Cpu& c, Difficulty r, gaddr<CrtFile> file);

// write(file): the record's length and fields (writer.h), as its reader
// reads them. Returns fseek's result.
int32_t write(rc::Cpu& c, Difficulty r, gaddr<CrtFile> file);

} // namespace difficulty

} // namespace civ3::biq

CIV3_NATIVE(thiscall, civ3::biq::difficulty::write, biq_difficulty_write);
CIV3_NATIVE(thiscall, civ3::biq::difficulty::read, biq_difficulty_read);
