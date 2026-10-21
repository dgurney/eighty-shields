// The scenario's ERAS records (docs/re/bic.md, "The other sections"): the
// four eras, with the names their researchers take.
#pragma once

#include "civ3/view.h"

namespace civ3::biq {

struct EraLayout {
	uint32_t unread;                   // 0x000, of the record's length, the bytes not read
	char name[64];                     // 0x004
	char civilopedia_entry[32];        // 0x044
	char researcher_names[5][32];      // 0x064
	int32_t researcher_name_count;     // 0x104, of researcher_names, those used
	int32_t unknown_108;               // 0x108, 1 from the constructor, and in conquests.biq
};
static_assert(offsetof(EraLayout, name) == 0x004);
static_assert(offsetof(EraLayout, civilopedia_entry) == 0x044);
static_assert(offsetof(EraLayout, researcher_names) == 0x064);
static_assert(offsetof(EraLayout, researcher_name_count) == 0x104);
static_assert(offsetof(EraLayout, unknown_108) == 0x108);
static_assert(sizeof(EraLayout) == 0x10c);

struct Era : View<Era, EraLayout> {
	using View::View;
	static constexpr uint32_t tag = fourcc("ERAS");
	CIV3_FIELD(unread) CIV3_FIELD(name) CIV3_FIELD(civilopedia_entry) CIV3_FIELD(researcher_names)
	CIV3_FIELD(researcher_name_count) CIV3_FIELD(unknown_108)

	// The count the loader expects, which it only reports an error for.
	static constexpr int32_t expected_count = 4;
};

} // namespace civ3::biq
