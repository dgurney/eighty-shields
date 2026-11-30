// The shared cursor used while measuring and drawing paragraphs.
#pragma once

#include "civ3/guest/override.h"

namespace civ3 {
struct TextFlow {
	int32_t x, y, width, used;
	CIV3_FIELDS(x, y, width, used)
};
static_assert(offsetof(TextFlow, y) == 4);
static_assert(offsetof(TextFlow, width) == 8);
static_assert(offsetof(TextFlow, used) == 12);
static_assert(sizeof(TextFlow) == 16);

} // namespace civ3
