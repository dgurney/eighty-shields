// The scenario's resources, its GOOD section: one record per resource, whose
// fields are the file's from the record's length on. A tile's resource is
// its index in the scenario's array. The reader, the constructor and the
// write are in civ3/game/biq/resource.cpp.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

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
	CIV3_FIELDS(unread, name, civilopedia_entry, type, appearance_ratio, disappearance_probability, icon,
	            required_tech, food, shields, commerce)

	enum Type : int32_t { bonus = 0, luxury = 1, strategic = 2 };
};

namespace resource {

gaddr<int32_t> construct(rc::Cpu& c, Resource r);
int32_t read(rc::Cpu& c, Resource r, gaddr<CrtFile> file);

// write(file): the record's length and fields (writer.h), as its reader
// reads them. Returns fseek's result.
int32_t write(rc::Cpu& c, Resource r, gaddr<CrtFile> file);
// Its type: a luxury or a strategic resource is one that trades, a bonus
// one does not.
bool is_tradable(rc::Cpu& c, Resource r);
bool is_luxury(rc::Cpu& c, Resource r);
bool is_strategic(rc::Cpu& c, Resource r);

} // namespace resource

} // namespace civ3::biq

CIV3_NATIVE(thiscall, civ3::biq::resource::write, resource_write);
CIV3_NATIVE(thiscall, civ3::biq::resource::is_tradable, resource_is_tradable);
CIV3_NATIVE(thiscall, civ3::biq::resource::is_luxury, resource_is_luxury);
CIV3_NATIVE(thiscall, civ3::biq::resource::is_strategic, resource_is_strategic);
CIV3_NATIVE(thiscall, civ3::biq::resource::construct, resource_construct);
CIV3_NATIVE(thiscall, civ3::biq::resource::read, resource_read);
