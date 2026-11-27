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
struct SurfaceFrame : View<SurfaceFrame, SurfaceFrameLayout> {
	using View::View;
	CIV3_FIELDS(corners, horizontal, vertical, background, key)
};
} // namespace civ3
