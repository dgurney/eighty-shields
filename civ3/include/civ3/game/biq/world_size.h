// The scenario's WSIZ records, the world sizes from Tiny to Huge.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3::biq {

struct WorldSizeLayout {
	uint32_t unread;                   // 0x00, of the record's length, the bytes not read
	int32_t optimal_cities;            // 0x04, 16 from the constructor
	int32_t tech_rate;                 // 0x08, 1000 from the constructor
	uint8_t unknown_0c[24];            // 0x0c, one field of the reader's; the constructor leaves it
	char name[32];                     // 0x24
	int32_t height;                    // 0x44, 100 from the constructor
	int32_t civ_distance;              // 0x48, 1 from the constructor
	int32_t civ_count;                 // 0x4c, 8 from the constructor
	int32_t width;                     // 0x50, 100 from the constructor
};
static_assert(offsetof(WorldSizeLayout, optimal_cities) == 0x04);
static_assert(offsetof(WorldSizeLayout, tech_rate) == 0x08);
static_assert(offsetof(WorldSizeLayout, unknown_0c) == 0x0c);
static_assert(offsetof(WorldSizeLayout, name) == 0x24);
static_assert(offsetof(WorldSizeLayout, height) == 0x44);
static_assert(offsetof(WorldSizeLayout, civ_distance) == 0x48);
static_assert(offsetof(WorldSizeLayout, civ_count) == 0x4c);
static_assert(offsetof(WorldSizeLayout, width) == 0x50);
static_assert(sizeof(WorldSizeLayout) == 0x54);

struct WorldSize : View<WorldSize, WorldSizeLayout> {
	using View::View;
	static constexpr uint32_t tag = fourcc("WSIZ");
	CIV3_FIELDS(unread, optimal_cities, tech_rate, unknown_0c, name, height, civ_distance, civ_count, width)

	// The count the loader expects, which it only reports an error for.
	static constexpr int32_t expected_count = 5;
};

namespace world_size {

int32_t read(rc::Cpu& c, WorldSize r, gaddr<CrtFile> file);

// write(file): the record's length and fields (writer.h), as its reader
// reads them. Returns fseek's result.
int32_t write(rc::Cpu& c, WorldSize r, gaddr<CrtFile> file);

} // namespace world_size

} // namespace civ3::biq

CIV3_NATIVE(thiscall, civ3::biq::world_size::write, biq_world_size_write);
CIV3_NATIVE(thiscall, civ3::biq::world_size::read, biq_world_size_read);
