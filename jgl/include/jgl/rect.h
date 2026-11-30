// A RECT, as jgl.dll and the exe pass rectangles.
#pragma once

#include "civ3/guest/view.h"

#include <cstdint>

namespace jgl {

struct Rect {
	int32_t left;
	int32_t top;
	int32_t right;
	int32_t bottom;
	CIV3_FIELDS(left, top, right, bottom)
};
static_assert(sizeof(Rect) == 0x10);

} // namespace jgl
