// A scenario's TECH record, a tech: its fields as in the BIQ file, from the
// length on. Its reader and write are civ3/game/biq/tech.cpp.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3::biq {

struct Tech {
	uint32_t unread;                   // 0x00, the record's length, then what is left of it
	FixedString<32> name;              // 0x04
	FixedString<32> civilopedia;       // 0x24, TECH_Bronze_Working
	int32_t cost;                      // 0x44
	int32_t era;                       // 0x48, or -1, which the loader does not count
	int32_t icon;                      // 0x4c [guess: the BIQ's advance icon]; the init leaves it
	int32_t x;                         // 0x50, in the tech tree
	int32_t y;                         // 0x54
	int32_t prerequisites[4];          // 0x58, techs, or -1; read as one field
	uint32_t flags;                    // 0x68
	uint32_t flavours;                 // 0x6c, a bit per flavour
	int32_t format;                    // 0x70, the record's: 0 is converted to 1
	static constexpr uint32_t tag = fourcc("TECH");
	CIV3_FIELDS(unread, name, civilopedia, cost, era, icon, x, y, prerequisites, flags, flavours, format)

	// A format of 0 kept the flavours in bits 10 to 16; the reader moves them
	// to 0 to 6 and sets this one.
	static constexpr int32_t current_format = 1;
	static constexpr uint32_t old_flavours = 0x1fc00;
};
static_assert(offsetof(Tech, name) == 0x04);
static_assert(offsetof(Tech, civilopedia) == 0x24);
static_assert(offsetof(Tech, cost) == 0x44);
static_assert(offsetof(Tech, era) == 0x48);
static_assert(offsetof(Tech, icon) == 0x4c);
static_assert(offsetof(Tech, x) == 0x50);
static_assert(offsetof(Tech, y) == 0x54);
static_assert(offsetof(Tech, prerequisites) == 0x58);
static_assert(offsetof(Tech, flags) == 0x68);
static_assert(offsetof(Tech, flavours) == 0x6c);
static_assert(offsetof(Tech, format) == 0x70);
static_assert(sizeof(Tech) == 0x74);

namespace tech {

gaddr<int32_t> init(Tech* t);
int32_t read(Tech* t, gaddr<CrtFile> file);

// write(file): the record's length and fields (writer.h), as its reader
// reads them. Returns fseek's result.
int32_t write(Tech* t, gaddr<CrtFile> file);

} // namespace tech

} // namespace civ3::biq

