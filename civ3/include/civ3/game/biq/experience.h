// The scenario's EXPR records, the units' experience levels (docs/re/bic.md,
// "The other sections"): Conscript, Regular, Veteran and Elite.
#pragma once

#include "civ3/view.h"

namespace civ3::biq {

struct ExperienceLayout {
	uint32_t unread;                   // 0x00, of the record's length, the bytes not read
	char name[32];                     // 0x04
	int32_t base_hit_points;           // 0x24, 1 from the constructor
	int32_t retreat_bonus;             // 0x28, a percentage
};
static_assert(offsetof(ExperienceLayout, name) == 0x04);
static_assert(offsetof(ExperienceLayout, base_hit_points) == 0x24);
static_assert(offsetof(ExperienceLayout, retreat_bonus) == 0x28);
static_assert(sizeof(ExperienceLayout) == 0x2c);

struct Experience : View<Experience, ExperienceLayout> {
	using View::View;
	static constexpr uint32_t tag = fourcc("EXPR");
	CIV3_FIELD(unread) CIV3_FIELD(name) CIV3_FIELD(base_hit_points) CIV3_FIELD(retreat_bonus)

	// The count the loader expects, which it only reports an error for.
	static constexpr int32_t expected_count = 4;
};

} // namespace civ3::biq
