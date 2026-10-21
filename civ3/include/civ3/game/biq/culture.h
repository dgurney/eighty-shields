// The scenario's CULT records, the opinions a culture has of a stronger one
// (docs/re/bic.md, "The other sections"), from "in awe of" to "disdainful of".
#pragma once

#include "civ3/view.h"

namespace civ3::biq {

struct CultureLayout {
	uint32_t unread;                   // 0x00, of the record's length, the bytes not read
	char name[64];                     // 0x04
	int32_t propaganda_chance;         // 0x44
	int32_t ratio_percent;             // 0x48, ratio_numerator * 100 / ratio_denominator in the files seen
	int32_t ratio_denominator;         // 0x4c, 1 from the constructor
	int32_t ratio_numerator;           // 0x50, 1 from the constructor
	int32_t initial_resistance_chance; // 0x54
	int32_t continued_resistance_chance; // 0x58
};
static_assert(offsetof(CultureLayout, name) == 0x04);
static_assert(offsetof(CultureLayout, propaganda_chance) == 0x44);
static_assert(offsetof(CultureLayout, ratio_percent) == 0x48);
static_assert(offsetof(CultureLayout, ratio_denominator) == 0x4c);
static_assert(offsetof(CultureLayout, ratio_numerator) == 0x50);
static_assert(offsetof(CultureLayout, initial_resistance_chance) == 0x54);
static_assert(offsetof(CultureLayout, continued_resistance_chance) == 0x58);
static_assert(sizeof(CultureLayout) == 0x5c);

struct Culture : View<Culture, CultureLayout> {
	using View::View;
	static constexpr uint32_t tag = fourcc("CULT");
	CIV3_FIELD(unread) CIV3_FIELD(name) CIV3_FIELD(propaganda_chance) CIV3_FIELD(ratio_percent)
	CIV3_FIELD(ratio_denominator) CIV3_FIELD(ratio_numerator) CIV3_FIELD(initial_resistance_chance)
	CIV3_FIELD(continued_resistance_chance)

	// The bytes a section before version 4.00 has between its tag and its
	// count, which the loader skips.
	static constexpr int32_t gap_before_4_00 = 8;
};

} // namespace civ3::biq
