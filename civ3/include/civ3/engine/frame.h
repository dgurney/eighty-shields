// The corners, tiled edges and backing surface of an engine frame.
#pragma once
#include "civ3/engine/pcx.h"
namespace civ3 {
struct SurfaceFrameLayout {
	gaddr<Sprite> corners[4];
	gaddr<Sprite> horizontal[2];
	gaddr<Sprite> vertical[2];
	gaddr<Surface> background;
	uint32_t key;
};
static_assert(offsetof(SurfaceFrameLayout, horizontal) == 0x10);
static_assert(offsetof(SurfaceFrameLayout, vertical) == 0x18);
static_assert(offsetof(SurfaceFrameLayout, background) == 0x20);
static_assert(offsetof(SurfaceFrameLayout, key) == 0x24);
static_assert(sizeof(SurfaceFrameLayout) == 0x28);
struct SurfaceFrame : View<SurfaceFrame, SurfaceFrameLayout> {
	using View::View;
	CIV3_FIELDS(corners, horizontal, vertical, background, key)
};
} // namespace civ3
