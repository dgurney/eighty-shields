// The scenario's resources, its GOOD section (docs/re/bic.md, "PRTO, TERR
// and GOOD"): one record per resource, whose fields are the file's from the
// record's length on, the same in both releases. A tile's resource is its
// index in the scenario's array. The reader and the constructor are in
// civ3/game/biq/resource.cpp.
#pragma once

#include "civ3/view.h"

namespace civ3::biq {

struct ResourceLayout {
	uint32_t unread;                   // 0x00, of the record's length, the bytes not read
	char name[24];                     // 0x04
	char civilopedia_entry[32];        // 0x1c
	int32_t type;                      // 0x3c, Resource::bonus, luxury or strategic
	int32_t appearance_ratio;          // 0x40
	int32_t disappearance_probability; // 0x44
	int32_t icon;                      // 0x48
	int32_t required_tech;             // 0x4c, a TECH record's index, or -1
	int32_t food;                      // 0x50
	int32_t shields;                   // 0x54
	int32_t commerce;                  // 0x58
};
static_assert(offsetof(ResourceLayout, name) == 0x04);
static_assert(offsetof(ResourceLayout, civilopedia_entry) == 0x1c);
static_assert(offsetof(ResourceLayout, type) == 0x3c);
static_assert(offsetof(ResourceLayout, appearance_ratio) == 0x40);
static_assert(offsetof(ResourceLayout, disappearance_probability) == 0x44);
static_assert(offsetof(ResourceLayout, icon) == 0x48);
static_assert(offsetof(ResourceLayout, required_tech) == 0x4c);
static_assert(offsetof(ResourceLayout, food) == 0x50);
static_assert(offsetof(ResourceLayout, shields) == 0x54);
static_assert(offsetof(ResourceLayout, commerce) == 0x58);
static_assert(sizeof(ResourceLayout) == 0x5c);

struct Resource : View<Resource, ResourceLayout> {
	using View::View;
	static constexpr uint32_t tag = fourcc("GOOD");
	CIV3_FIELD(unread) CIV3_FIELD(name) CIV3_FIELD(civilopedia_entry) CIV3_FIELD(type)
	CIV3_FIELD(appearance_ratio) CIV3_FIELD(disappearance_probability) CIV3_FIELD(icon) CIV3_FIELD(required_tech)
	CIV3_FIELD(food) CIV3_FIELD(shields) CIV3_FIELD(commerce)

	enum Type : int32_t { bonus = 0, luxury = 1, strategic = 2 };
};

} // namespace civ3::biq
