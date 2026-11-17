// jgl.dll's surfaces (vtable 0x10068238), as the sprites' draws use them:
// through the slots of their vtable, the pixel format that slot 0xe4 points
// to, and the RECTs that slots 0xcc and 0xd4 point to. The exe calls the same
// slots (civ3/include/civ3/engine/pcx.h's jgl_surface).
#pragma once

#include "civ3/view.h"

#include <cstddef>
#include <cstdint>

namespace jgl {

// A RECT.
struct RectLayout {
	int32_t left;
	int32_t top;
	int32_t right;
	int32_t bottom;
};
static_assert(sizeof(RectLayout) == 0x10);
struct Rect : civ3::View<Rect, RectLayout> {
	using View::View;
	CIV3_FIELDS(left, top, right, bottom)
};

// A surface's pixel format (its +0x24).
struct SurfaceFormatLayout {
	static constexpr bool partial = true;

	int32_t bits;   // 8 or 16
	int32_t rgb565; // 0 where its 16-bit pixels are RGB555, 1 where RGB565
};
static_assert(offsetof(SurfaceFormatLayout, rgb565) == 0x4);
struct SurfaceFormat : civ3::View<SurfaceFormat, SurfaceFormatLayout> {
	using View::View;
	CIV3_FIELDS(bits, rgb565)
};

// The slots of a surface's vtable, all thiscall.
namespace surface_slot {
inline constexpr uint32_t lock = 0x10;    // (): its pixels, locked once more, or null for one without
inline constexpr uint32_t bits16 = 0x20;  // (): its pixels, locked once more (lock again)
inline constexpr uint32_t unlock = 0x24;  // (count): as many locks undone
inline constexpr uint32_t clip = 0xcc;    // (): its clip RECT
inline constexpr uint32_t pitch = 0xe0;   // (): the pixels of a row
inline constexpr uint32_t format = 0xe4;  // (): its SurfaceFormat
inline constexpr uint32_t palette = 0xe8; // (): its palette, or null
} // namespace surface_slot

struct SurfaceLayout {
	static constexpr bool partial = true;

	uint32_t vtable;
};
struct Surface : civ3::View<Surface, SurfaceLayout> {
	using View::View;
	CIV3_FIELDS(vtable)
};

} // namespace jgl
