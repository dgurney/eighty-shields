// The scenario's DIFF records, the difficulty levels (docs/re/bic.md, "The
// other sections"), as their reader reads them from the file.
#pragma once

#include "civ3/view.h"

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
	CIV3_FIELD(unread) CIV3_FIELD(name) CIV3_FIELD(content_citizens) CIV3_FIELD(max_government_transition)
	CIV3_FIELD(ai_defensive_start_units) CIV3_FIELD(ai_offensive_start_units) CIV3_FIELD(extra_start_unit_1)
	CIV3_FIELD(extra_start_unit_2) CIV3_FIELD(additional_free_support) CIV3_FIELD(bonus_per_city)
	CIV3_FIELD(barbarian_attack_bonus) CIV3_FIELD(cost_factor) CIV3_FIELD(optimal_cities_percent)
	CIV3_FIELD(ai_trade_rate) CIV3_FIELD(corruption_percent) CIV3_FIELD(quelled_citizens)
};

} // namespace civ3::biq
