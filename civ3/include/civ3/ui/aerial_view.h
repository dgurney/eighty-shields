// The aerial view (the global aerial_view): the screen that shows a city
// from above, which the city screen's button and the cultural advisor open
// (aerial_view_open).
#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3 {

// The view, as far as its start-up writes it and its release
// (aerial_view_release, 0x00415ed0) reads it: its sprites, each an object
// of the heap that its vtable's slot 0 deletes, or null, and its tables.
struct AerialViewLayout {
	static constexpr bool partial = true;

	uint8_t pad0[0xc54];
	embed<Surface> surface;            // 0x0c54, which the release releases
	int32_t unknown_f0c;               // 0x0f0c, -1 from the release
	uint8_t pad1[0xf14 - 0xf10];
	// A box (left, top, right, bottom) at the screen's top right [guess:
	// its close button's].
	int32_t box[4];                    // 0x0f14
	uint8_t pad2[0xf60 - 0xf24];
	uint8_t unknown_f60[0x4f];         // 0x0f60
	uint8_t pad3[0x1000 - 0xfaf];
	int32_t unknown_1000[0x4f];        // 0x1000, -6 from the start-up
	uint8_t pad4[0x1278 - 0x113c];
	// Two arrays of 0x9e sprites, the start-up clears the first 0x4f of
	// each, the release deletes all of them.
	uint32_t sprites_1278[0x9e];       // 0x1278
	uint32_t sprites_14f0[0x9e];       // 0x14f0
	uint32_t sprites_1768[0xc];        // 0x1768
	uint32_t sprites_1798[0xc];        // 0x1798
	uint32_t sprites_17c8[0xf];        // 0x17c8
	uint32_t sprites_1804[3];          // 0x1804
	uint32_t sprites_1810[0xe];        // 0x1810
	uint8_t pad5[0x1d48 - 0x1848];
	int32_t unknown_1d48[6];           // 0x1d48
	int32_t unknown_1d60[4];           // 0x1d60
	int32_t unknown_1d70[6];           // 0x1d70
	int32_t unknown_1d88[4];           // 0x1d88
	int32_t unknown_1d98[8];           // 0x1d98
	int32_t unknown_1db8[8];           // 0x1db8
	int32_t unknown_1dd8[0xdd];        // 0x1dd8, -8 from the start-up
	int32_t unknown_214c[0xff];        // 0x214c, -1 from the start-up
	int32_t unknown_2548;              // 0x2548
	int32_t unknown_254c;              // 0x254c
	int32_t unknown_2550;              // 0x2550, -1 from the start-up
	uint8_t pad6[0x294c - 0x2554];
	int32_t unknown_294c;              // 0x294c, 4 from the start-up
};
static_assert(offsetof(AerialViewLayout, surface) == 0xc54);
static_assert(offsetof(AerialViewLayout, unknown_f0c) == 0xf0c);
static_assert(offsetof(AerialViewLayout, box) == 0xf14);
static_assert(offsetof(AerialViewLayout, unknown_f60) == 0xf60);
static_assert(offsetof(AerialViewLayout, unknown_1000) == 0x1000);
static_assert(offsetof(AerialViewLayout, sprites_1278) == 0x1278);
static_assert(offsetof(AerialViewLayout, sprites_14f0) == 0x14f0);
static_assert(offsetof(AerialViewLayout, sprites_1768) == 0x1768);
static_assert(offsetof(AerialViewLayout, sprites_1798) == 0x1798);
static_assert(offsetof(AerialViewLayout, sprites_17c8) == 0x17c8);
static_assert(offsetof(AerialViewLayout, sprites_1804) == 0x1804);
static_assert(offsetof(AerialViewLayout, sprites_1810) == 0x1810);
static_assert(offsetof(AerialViewLayout, unknown_1d48) == 0x1d48);
static_assert(offsetof(AerialViewLayout, unknown_1d60) == 0x1d60);
static_assert(offsetof(AerialViewLayout, unknown_1d70) == 0x1d70);
static_assert(offsetof(AerialViewLayout, unknown_1d88) == 0x1d88);
static_assert(offsetof(AerialViewLayout, unknown_1d98) == 0x1d98);
static_assert(offsetof(AerialViewLayout, unknown_1db8) == 0x1db8);
static_assert(offsetof(AerialViewLayout, unknown_1dd8) == 0x1dd8);
static_assert(offsetof(AerialViewLayout, unknown_214c) == 0x214c);
static_assert(offsetof(AerialViewLayout, unknown_2548) == 0x2548);
static_assert(offsetof(AerialViewLayout, unknown_2550) == 0x2550);
static_assert(offsetof(AerialViewLayout, unknown_294c) == 0x294c);

struct AerialView : View<AerialView, AerialViewLayout> {
	using View::View;
	CIV3_FIELDS(surface, unknown_f0c, box, unknown_f60, unknown_1000, sprites_1278, sprites_14f0, sprites_1768,
	            sprites_1798, sprites_17c8, sprites_1804, sprites_1810, unknown_1d48, unknown_1d60, unknown_1d70,
	            unknown_1d88, unknown_1d98, unknown_1db8, unknown_1dd8, unknown_214c, unknown_2548, unknown_254c,
	            unknown_2550, unknown_294c)
};

} // namespace civ3
