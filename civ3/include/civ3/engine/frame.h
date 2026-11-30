// The corners, tiled edges and backing surface of an engine frame.
#pragma once
#include "civ3/engine/pcx.h"
namespace civ3 {
struct SurfaceFrame {
	Sprite* corners[4];
	Sprite* horizontal[2];
	Sprite* vertical[2];
	Surface* background;
	uint32_t key;
	CIV3_FIELDS(corners, horizontal, vertical, background, key)
};

} // namespace civ3
