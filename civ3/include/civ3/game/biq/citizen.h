// A scenario's CTZN record, a kind of citizen (docs/re/bic.md, "BLDG, TECH,
// GOVT, RACE and CTZN"): its fields as in the BIQ file, from the length on.
// The same in both releases; its constructor and reader are in
// civ3/game/biq/citizen.cpp.
#pragma once

#include "civ3/view.h"

namespace civ3::biq {

struct CitizenLayout {
	uint32_t unread;                   // 0x00, the record's length, then what is left of it
	int32_t is_default;                // 0x04, the scenario's default_citizen is the last with it set
	char name[32];                     // 0x08
	char civilopedia[32];              // 0x28
	char plural[32];                   // 0x48
	int32_t required_tech;             // 0x68, or -1
	int32_t luxury;                    // 0x6c, read with research and tax as one field
	int32_t research;                  // 0x70
	int32_t tax;                       // 0x74
	int32_t corruption;                // 0x78
	int32_t construction;              // 0x7c
};
static_assert(offsetof(CitizenLayout, is_default) == 0x04);
static_assert(offsetof(CitizenLayout, name) == 0x08);
static_assert(offsetof(CitizenLayout, civilopedia) == 0x28);
static_assert(offsetof(CitizenLayout, plural) == 0x48);
static_assert(offsetof(CitizenLayout, required_tech) == 0x68);
static_assert(offsetof(CitizenLayout, luxury) == 0x6c);
static_assert(offsetof(CitizenLayout, research) == 0x70);
static_assert(offsetof(CitizenLayout, tax) == 0x74);
static_assert(offsetof(CitizenLayout, corruption) == 0x78);
static_assert(offsetof(CitizenLayout, construction) == 0x7c);
static_assert(sizeof(CitizenLayout) == 0x80);

struct Citizen : View<Citizen, CitizenLayout> {
	using View::View;
	static constexpr uint32_t tag = fourcc("CTZN");
	CIV3_FIELD(unread) CIV3_FIELD(is_default) CIV3_FIELD(name) CIV3_FIELD(civilopedia) CIV3_FIELD(plural)
	CIV3_FIELD(required_tech) CIV3_FIELD(luxury) CIV3_FIELD(research) CIV3_FIELD(tax) CIV3_FIELD(corruption)
	CIV3_FIELD(construction)
};

} // namespace civ3::biq
