// The scenario's EXPR records, the units' experience levels: Conscript,
// Regular, Veteran and Elite.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3::biq {

struct Experience {
	uint32_t unread;                   // 0x00, of the record's length, the bytes not read
	FixedString<32> name;              // 0x04
	int32_t base_hit_points;           // 0x24, 1 from the constructor
	int32_t retreat_bonus;             // 0x28, a percentage
	static constexpr uint32_t tag = fourcc("EXPR");
	CIV3_FIELDS(unread, name, base_hit_points, retreat_bonus)
};
static_assert(offsetof(Experience, name) == 0x04);
static_assert(offsetof(Experience, base_hit_points) == 0x24);
static_assert(offsetof(Experience, retreat_bonus) == 0x28);
static_assert(sizeof(Experience) == 0x2c);

namespace experience {

int32_t read(Experience* r, gaddr<CrtFile> file);

// write(file): the record's length and fields (writer.h), as its reader
// reads them. Returns fseek's result.
int32_t write(Experience* r, gaddr<CrtFile> file);

} // namespace experience

} // namespace civ3::biq

